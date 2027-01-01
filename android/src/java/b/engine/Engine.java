package b.engine;

import android.app.Application;
import android.content.Context;
import android.provider.Settings;

import org.chromium.base.ApplicationState;
import org.chromium.base.ApplicationStatus;
import org.chromium.base.CommandLine;
import org.chromium.base.ContextUtils;
import org.chromium.base.PathUtils;
import org.chromium.base.library_loader.LibraryLoader;
import org.chromium.base.library_loader.LibraryProcessType;
import org.chromium.blink.mojom.Authenticator;
import org.chromium.build.annotations.NullMarked;
import org.chromium.base.memory.MemoryPressureMonitor;
import org.chromium.build.annotations.Nullable;
import org.chromium.components.webauthn.AuthenticatorFactory;
import org.chromium.components.webauthn.WebauthnMode;
import org.chromium.components.webauthn.WebauthnModeProvider;
import org.chromium.content_public.browser.BrowserStartupController;
import org.chromium.content_public.browser.ChildProcessLauncherHelper;
import org.chromium.content_public.browser.InterfaceRegistrar;
import org.chromium.content_public.browser.WebContents;
import org.chromium.net.NetworkChangeNotifier;

import org.jni_zero.CalledByNative;
import org.jni_zero.JNINamespace;
import org.jni_zero.NativeMethods;

import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Map;
import java.util.function.BiConsumer;
import java.util.function.Consumer;

@JNINamespace("engine")
@NullMarked
public final class Engine {
    public static final int ADDRESS = 1, TITLE = 1 << 1, LOADING = 1 << 2, SECURITY = 1 << 3,
                            COLOR = 1 << 5, ICON = 1 << 6, FULLSCREEN = 1 << 8, CRASH = 1 << 9,
                            MATCHES = 1 << 10, PROBLEM = 1 << 11, HISTORY = 1 << 15,
                            PROGRESS = 1 << 16, PAINTED = 1 << 24;
    public static final int BACK = 0, FORWARD = 1, RELOAD = 2, STOP = 3, SHOW = 4, HIDE = 5,
                            UNLOAD = 7;
    public static final int IS_LOADING = 1, CAN_GO_BACK = 1 << 1, CAN_GO_FORWARD = 1 << 2,
                            IS_SECURE = 1 << 3, IS_FULLSCREEN = 1 << 6, IS_CRASHED = 1 << 7;

    public static final int DO_NOT_SELL = 0, DARK_PAGES = 1, BLOCK_COOKIES = 2, CAREFUL = 5,
                            SECURE_FIRST = 6, AHEAD = 7, KEEP_SESSION = 8, TIDY_LINKS = 9,
                            SAVER = 10, NO_AUTOPLAY = 11, STILL = 12, DISGUISE = 13,
                            HIDE_FONTS = 15;
    public static final int MUTE = 8, UNMUTE = 9, EXIT_FULLSCREEN = 10, PLAY = 24, PAUSE_MEDIA = 25,
                            NEXT = 26, PREVIOUS = 27, POP_OUT = 28, POP_IN = 29;

    public static final int MEDIA = 1 << 18;

    public interface Host {
        void ready();
        void changed(long tab, int what);

        boolean opened(long from, long tab);

        default boolean opened(long from, long tab, int place) {
            return opened(from, tab);
        }

        default void addon(String id, long tab) {}

        default boolean want(int what, String addon, long tab, int index) {
            return false;
        }
        void closed(long tab);
        void ask(long tab, long request, int question, String site, String detail);

        default void updated(long request, String detail) {}

        default void dropped(long request) {}

        default void menu(long tab, Menu menu) {}
        default void notice(Notice notice) {}
        default void unnotice(String id) {}

        default void printed(long tab, String title, byte[] pdf) {}

        default void said(long tab, long script, long page, String site, String value) {}

        default void floated(long tab, boolean on, int width, int height) {}

        default void download(Download download) {}
        void failed();
    }

    public record Menu(int x, int y, String link, String image, String selection, String title,
            int kind, int can, boolean editable) {}

    public record Notice(String id, String site, String title, String body, byte[] icon,
            boolean silent, boolean persistent) {}

    public record Download(long id, String file, String address, long received, long total,
            int state, boolean secret) {}

    public static final int RUNNING = 0, PAUSED = 1, DONE = 2, FAILED = 3, CANCELLED = 4;
    public static final int PAUSE = 0, RESUME = 1, CANCEL = 2;
    public static final int CAN_UNDO = 1, CAN_REDO = 1 << 1, CAN_CUT = 1 << 2, CAN_COPY = 1 << 3,
                            CAN_PASTE = 1 << 4, CAN_DELETE = 1 << 5, CAN_SELECT_ALL = 1 << 6,
                            CAN_PASTE_PLAIN = 1 << 7, CAN_LOOP = 1 << 8, CAN_SHOW_CONTROLS = 1 << 9,
                            CAN_FLOAT = 1 << 10, LOOPS = 1 << 11, SHOWS_CONTROLS = 1 << 12,
                            FLOATS = 1 << 13;
    public static final int COPY_IMAGE = 0, SAVE_IMAGE = 1;

    private static @Nullable Host sHost;
    private static boolean sBegun;
    private static boolean sStarted;

    private Engine() {}

    public static void attach(Application app) {
        boolean main = !ContextUtils.getProcessName().contains(":");
        ContextUtils.initApplicationContext(app);
        LibraryLoader.getInstance().setLibraryProcessType(
                main ? LibraryProcessType.PROCESS_BROWSER : LibraryProcessType.PROCESS_CHILD);
        if (main) {
            PathUtils.setPrivateDataDirectorySuffix("engine");
            ApplicationStatus.initialize(app);
        }
    }

    public static void created() {
        if (ContextUtils.getProcessName().contains(":")) return;
        NetworkChangeNotifier.init();
        NetworkChangeNotifier.setAutoDetectConnectivityState(true);

        MemoryPressureMonitor.INSTANCE.registerComponentCallbacks();
        ApplicationStatus.registerApplicationStateListener(state -> {
            if (state == ApplicationState.HAS_RUNNING_ACTIVITIES)
                MemoryPressureMonitor.INSTANCE.enablePolling();
            else if (state == ApplicationState.HAS_STOPPED_ACTIVITIES)
                MemoryPressureMonitor.INSTANCE.disablePolling();
            if (state == ApplicationState.HAS_STOPPED_ACTIVITIES) write();
        });
    }

    public static void run(
            Context context, String folder, String languages, byte[] key, Host host) {
        sHost = host;
        if (!CommandLine.isInitialized()) CommandLine.init(null);
        LibraryLoader.getInstance().ensureInitialized();
        ChildProcessLauncherHelper.warmUpOnAnyThread(context.getApplicationContext());
        if (!EngineJni.get().prepare(folder, languages, key)) {
            host.failed();
            return;
        }

        WebauthnModeProvider.getInstance().setGlobalWebauthnMode(WebauthnMode.CHROME_3PP_ENABLED);
        InterfaceRegistrar.Registry.addRenderFrameHostRegistrar((registry, frame) -> {
            if (frame != null)
                registry.addInterface(Authenticator.MANAGER, new AuthenticatorFactory(frame, null));
        });
        look(context);
        BrowserStartupController.getInstance().startBrowserProcessesAsync(
                LibraryProcessType.PROCESS_BROWSER, true, false, false,
                new BrowserStartupController.StartupCallback() {
                    @Override
                    public void onSuccess(
                            BrowserStartupController.@Nullable StartupMetrics metrics) {
                        sStarted = true;

                        ChildProcessLauncherHelper.initialize();
                        ChildProcessLauncherHelper.startBindingManagement(
                                ContextUtils.getApplicationContext());
                        tellReady();
                    }

                    @Override
                    public void onFailure() {
                        host.failed();
                    }
                });
    }

    public static void look(Context context) {
        boolean echo = Settings.System.getInt(
                               context.getContentResolver(), Settings.System.TEXT_SHOW_PASSWORD, 1)
                == 1;
        EngineJni.get().look(context.getResources().getConfiguration().fontScale, echo);
    }

    public static long open(boolean secret) {
        return EngineJni.get().open(secret);
    }
    public static void close(long tab) {
        EngineJni.get().close(tab);
    }
    public static boolean load(long tab, String address) {
        return EngineJni.get().load(tab, address);
    }
    public static final int WANT_FRONT = 0, WANT_MOVE = 1, WANT_PIN = 2, WANT_UNPIN = 3,
                            WANT_WINDOW = 4, WANT_CLOSE = 5;
    public static final int IN_FRONT = 0, BEHIND = 1, IN_WINDOW = 2, IN_POPUP = 3, IN_FLOAT = 4,
                            IN_ADDON = 5;

    public static void addAddon(String folder, BiConsumer<String, String> done) {
        EngineJni.get().addAddon(folder, carried(d -> {
            String[] both = new String(d, StandardCharsets.UTF_8).split("\0", 2);
            done.accept(both[0], both.length > 1 ? both[1] : "");
        }));
    }
    public static boolean dropAddon(String id) {
        return EngineJni.get().dropAddon(id);
    }

    public static String addons() {
        return EngineJni.get().addons();
    }

    public static String readAddon(String id, long tab) {
        return EngineJni.get().readAddon(id, tab);
    }
    public static void addonIcon(String id, long tab, int size, Consumer<byte[]> done) {
        EngineJni.get().addonIcon(id, tab, size, carried(done));
    }

    public static boolean pressAddon(String id, long tab) {
        return EngineJni.get().pressAddon(id, tab);
    }

    public static void arrange(
            int id, long[] tabs, long front, boolean focused, int width, int height) {
        EngineJni.get().arrange(id, tabs, front, focused, width, height);
    }

    public static long addonOptions(String id) {
        return EngineJni.get().addonOptions(id);
    }
    public static void set(int setting, boolean on) {
        EngineJni.get().set(setting, on);
    }

    public static void allowCookies(String site, boolean allow) {
        EngineJni.get().allowCookies(site, allow);
    }
    public static void allowPopups(String site, boolean allow) {
        EngineJni.get().allowPopups(site, allow);
    }

    public static boolean danger(byte[] marks) {
        return EngineJni.get().danger(marks);
    }

    public static void revoked(byte[] list) {
        EngineJni.get().revoked(list);
    }

    public static boolean restore(long tab, String history) {
        return EngineJni.get().restore(tab, history);
    }
    public static void act(long tab, int action) {
        EngineJni.get().act(tab, action);
    }
    public static int state(long tab) {
        return EngineJni.get().state(tab);
    }
    public static String read(long tab, int what) {
        return EngineJni.get().read(tab, what);
    }
    public static void answer(long request, boolean yes, String text) {
        EngineJni.get().answer(request, yes, text);
    }
    public static void go(long tab, int steps) {
        EngineJni.get().go(tab, steps);
    }
    public static void zoom(long tab, double percent) {
        EngineJni.get().zoom(tab, percent);
    }

    public static void find(long tab, String text, boolean forward, boolean again) {
        EngineJni.get().find(tab, text, forward, again);
    }

    public static long inspect(long tab, int x, int y) {
        return EngineJni.get().inspect(tab, x, y);
    }

    public static boolean kin(String ranges) {
        return EngineJni.get().kin(ranges);
    }

    public static boolean askOthers(String servers) {
        return EngineJni.get().askOthers(servers);
    }

    public static boolean resolver(String servers) {
        return EngineJni.get().resolver(servers);
    }
    public static long addScript(String code, boolean frames, boolean secret) {
        return EngineJni.get().addScript(code, frames, secret);
    }
    public static void removeScript(long script) {
        EngineJni.get().removeScript(script);
    }

    public static void say(long page, String code) {
        EngineJni.get().say(page, code);
    }

    @CalledByNative
    private static void onSaid(long tab, long script, long page, String site, String value) {
        if (sHost != null) sHost.said(tab, script, page, site, value);
    }

    public static void pack(long tab, Consumer<byte[]> done) {
        EngineJni.get().pack(tab, carried(done));
    }

    public static void unpack(long tab, byte[] parcel, Consumer<String> done) {
        EngineJni.get().unpack(
                tab, parcel, carried(d -> done.accept(new String(d, StandardCharsets.UTF_8))));
    }
    private static final Map<Long, Consumer<byte[]>> sCarried = new HashMap<>();
    private static long sCarry;

    private static long carried(Consumer<byte[]> done) {
        sCarried.put(++sCarry, done);
        return sCarry;
    }

    @CalledByNative
    private static void onCarried(long number, byte[] text) {
        Consumer<byte[]> done = sCarried.remove(number);
        if (done != null) done.accept(text);
    }

    public static void image(long tab, String address, int size, Consumer<byte[]> done) {
        EngineJni.get().image(tab, address, size, carried(done));
    }

    public static boolean isSite(String host) {
        return EngineJni.get().isSite(host);
    }
    static void bar(long tab, int height, boolean shrinks) {
        EngineJni.get().bar(tab, height, shrinks);
    }

    public static void write() {
        if (sBegun && sStarted) EngineJni.get().write();
    }
    static void hang(long tab, int from, int width, int height, int colour) {
        EngineJni.get().hang(tab, from, width, height, colour);
    }
    static void barState(long tab, boolean may, boolean shown, boolean glides) {
        EngineJni.get().barState(tab, may, shown, glides);
    }
    public static void print(long tab) {
        EngineJni.get().print(tab);
    }
    public static void seek(long tab, double seconds) {
        EngineJni.get().seek(tab, seconds);
    }
    public static void findStop(long tab) {
        EngineJni.get().findStop(tab);
    }
    public static void save(long tab, String address) {
        EngineJni.get().save(tab, address);
    }
    public static void download(long download, int action) {
        EngineJni.get().download(download, action);
    }
    public static void noticed(Notice notice, boolean clicked) {
        EngineJni.get().noticed(notice.id(), notice.site(), notice.persistent(), clicked);
    }

    public static void clear(String site, boolean data, boolean cache, double seconds) {
        EngineJni.get().clear(site, data, cache, seconds);
    }
    public static void menuAct(long tab, int action) {
        EngineJni.get().menuAct(tab, action);
    }
    static void floatSize(long tab, int width, int height) {
        EngineJni.get().floatSize(tab, width, height);
    }
    static void autofill(long tab) {
        EngineJni.get().autofill(tab);
    }
    static void keyboard(long tab, int width, int height, int covered) {
        EngineJni.get().keyboard(tab, width, height, covered);
    }
    static @Nullable WebContents page(long tab) {
        return EngineJni.get().page(tab);
    }

    private static void tellReady() {
        if (sBegun && sStarted && sHost != null) sHost.ready();
    }

    @CalledByNative
    private static void onReady() {
        sBegun = true;
        tellReady();
    }
    @CalledByNative
    private static void onChanged(long tab, int what) {
        if (sHost != null) sHost.changed(tab, what);
    }
    @CalledByNative
    private static boolean onWant(int what, String addon, long tab, int index) {
        return sHost != null && sHost.want(what, addon, tab, index);
    }
    @CalledByNative
    private static void onAddon(String id, long tab) {
        if (sHost != null) sHost.addon(id, tab);
    }
    @CalledByNative
    private static boolean onOpened(long from, long tab, int place) {
        return sHost != null && sHost.opened(from, tab, place);
    }
    @CalledByNative
    private static void onClosed(long tab) {
        if (sHost != null) sHost.closed(tab);
    }
    @CalledByNative
    private static void onAsk(long tab, long request, int question, String site, String detail) {
        if (sHost != null) sHost.ask(tab, request, question, site, detail);
    }

    @CalledByNative
    private static void onUpdated(long request, String detail) {
        if (sHost != null) sHost.updated(request, detail);
    }
    @CalledByNative
    private static void onDropped(long request) {
        if (sHost != null) sHost.dropped(request);
    }
    @CalledByNative
    private static void onMenu(long tab, int x, int y, String link, String image, String selection,
            String title, int kind, int can, boolean editable) {
        if (sHost != null)
            sHost.menu(tab, new Menu(x, y, link, image, selection, title, kind, can, editable));
    }
    @CalledByNative
    private static void onNotice(String id, String site, String title, String body, byte[] icon,
            boolean silent, boolean persistent) {
        if (sHost != null)
            sHost.notice(new Notice(id, site, title, body, icon, silent, persistent));
    }
    @CalledByNative
    private static void onUnnotice(String id) {
        if (sHost != null) sHost.unnotice(id);
    }
    @CalledByNative
    private static void onPrinted(long tab, String title, byte[] pdf) {
        if (sHost != null) sHost.printed(tab, title, pdf);
    }
    @CalledByNative
    private static void onFloated(long tab, boolean on, int width, int height) {
        if (sHost != null) sHost.floated(tab, on, width, height);
    }
    @CalledByNative
    private static void onDownload(long id, String file, String address, long received, long total,
            int state, boolean secret) {
        if (sHost != null)
            sHost.download(new Download(id, file, address, received, total, state, secret));
    }

    @NativeMethods
    interface Natives {
        boolean prepare(String folder, String languages, byte[] key);
        long open(boolean secret);
        void close(long tab);
        boolean load(long tab, String address);
        boolean restore(long tab, String history);
        void set(int setting, boolean on);
        void addAddon(String folder, long number);
        boolean dropAddon(String id);
        String addons();
        String readAddon(String id, long tab);
        void addonIcon(String id, long tab, int size, long number);
        boolean pressAddon(String id, long tab);
        long addonOptions(String id);
        void arrange(int id, long[] tabs, long front, boolean focused, int width, int height);
        void allowCookies(String site, boolean allow);
        void allowPopups(String site, boolean allow);
        boolean danger(byte[] marks);
        void revoked(byte[] list);
        void act(long tab, int action);
        int state(long tab);
        String read(long tab, int what);
        void answer(long request, boolean yes, String text);
        void autofill(long tab);
        void floatSize(long tab, int width, int height);
        boolean kin(String ranges);
        boolean askOthers(String servers);
        boolean resolver(String servers);
        void bar(long tab, int height, boolean shrinks);
        void write();
        void hang(long tab, int from, int width, int height, int colour);
        void barState(long tab, boolean may, boolean shown, boolean glides);
        void image(long tab, String address, int size, long number);
        boolean isSite(String host);
        void go(long tab, int steps);
        void zoom(long tab, double percent);
        void find(long tab, String text, boolean forward, boolean again);
        void findStop(long tab);
        void look(float text, boolean echo);
        long inspect(long tab, int x, int y);
        void print(long tab);
        void seek(long tab, double seconds);
        void save(long tab, String address);
        void download(long download, int action);
        void noticed(String id, String site, boolean persistent, boolean clicked);
        void clear(String site, boolean data, boolean cache, double seconds);
        void menuAct(long tab, int action);
        long addScript(String code, boolean frames, boolean secret);
        void removeScript(long script);
        void say(long page, String code);
        void pack(long tab, long number);
        void unpack(long tab, byte[] parcel, long number);
        void keyboard(long tab, int width, int height, int covered);
        @Nullable
        WebContents page(long tab);
    }
}

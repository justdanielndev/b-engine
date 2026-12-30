package b.engine;

import android.app.Application;
import android.content.Context;

import org.chromium.base.ApplicationStatus;
import org.chromium.base.CommandLine;
import org.chromium.base.ContextUtils;
import org.chromium.base.PathUtils;
import org.chromium.base.library_loader.LibraryLoader;
import org.chromium.base.library_loader.LibraryProcessType;
import org.chromium.blink.mojom.Authenticator;
import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;
import org.chromium.components.webauthn.AuthenticatorFactory;
import org.chromium.components.webauthn.WebauthnMode;
import org.chromium.components.webauthn.WebauthnModeProvider;
import org.chromium.content_public.browser.BrowserStartupController;
import org.chromium.content_public.browser.InterfaceRegistrar;
import org.chromium.content_public.browser.WebContents;
import org.chromium.net.NetworkChangeNotifier;

import org.jni_zero.CalledByNative;
import org.jni_zero.JNINamespace;
import org.jni_zero.NativeMethods;

@JNINamespace("engine")
@NullMarked
public final class Engine {
    public static final int ADDRESS = 1, TITLE = 1 << 1, LOADING = 1 << 2, CRASH = 1 << 9,
                            MATCHES = 1 << 10, PROBLEM = 1 << 11, PROGRESS = 1 << 16,
                            PAINTED = 1 << 24;
    public static final int BACK = 0, FORWARD = 1, RELOAD = 2, STOP = 3, SHOW = 4, HIDE = 5;
    public static final int IS_LOADING = 1, CAN_GO_BACK = 1 << 1, CAN_GO_FORWARD = 1 << 2,
                            IS_CRASHED = 1 << 7;
    public static final int MUTE = 8, UNMUTE = 9, PLAY = 24, PAUSE_MEDIA = 25, NEXT = 26,
                            PREVIOUS = 27, POP_OUT = 28, POP_IN = 29;

    public static final int MEDIA = 1 << 18;

    public interface Host {
        void ready();
        void changed(long tab, int what);

        boolean opened(long from, long tab);
        void closed(long tab);
        void ask(long tab, long request, int question, String site, String detail);

        default void updated(long request, String detail) {}

        default void dropped(long request) {}

        default void menu(long tab, Menu menu) {}
        default void notice(Notice notice) {}
        default void unnotice(String id) {}

        default void printed(long tab, String title, byte[] pdf) {}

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
    }

    public static void run(
            Context context, String folder, String languages, byte[] key, Host host) {
        sHost = host;
        if (!CommandLine.isInitialized()) CommandLine.init(null);
        LibraryLoader.getInstance().ensureInitialized();
        if (!EngineJni.get().prepare(folder, languages, key)) {
            host.failed();
            return;
        }

        WebauthnModeProvider.getInstance().setGlobalWebauthnMode(WebauthnMode.CHROME_3PP_ENABLED);
        InterfaceRegistrar.Registry.addRenderFrameHostRegistrar((registry, frame) -> {
            if (frame != null)
                registry.addInterface(Authenticator.MANAGER, new AuthenticatorFactory(frame, null));
        });
        BrowserStartupController.getInstance().startBrowserProcessesAsync(
                LibraryProcessType.PROCESS_BROWSER, true, false, false,
                new BrowserStartupController.StartupCallback() {
                    @Override
                    public void onSuccess(
                            BrowserStartupController.@Nullable StartupMetrics metrics) {
                        sStarted = true;
                        tellReady();
                    }

                    @Override
                    public void onFailure() {
                        host.failed();
                    }
                });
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
    private static boolean onOpened(long from, long tab) {
        return sHost != null && sHost.opened(from, tab);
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
        void act(long tab, int action);
        int state(long tab);
        String read(long tab, int what);
        void answer(long request, boolean yes, String text);
        void autofill(long tab);
        void floatSize(long tab, int width, int height);
        void go(long tab, int steps);
        void zoom(long tab, double percent);
        void find(long tab, String text, boolean forward, boolean again);
        void findStop(long tab);
        long inspect(long tab, int x, int y);
        void print(long tab);
        void seek(long tab, double seconds);
        void save(long tab, String address);
        void download(long download, int action);
        void noticed(String id, String site, boolean persistent, boolean clicked);
        void clear(String site, boolean data, boolean cache, double seconds);
        void menuAct(long tab, int action);
        @Nullable
        WebContents page(long tab);
    }
}

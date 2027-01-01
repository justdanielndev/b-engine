package b.engine;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.ComponentCallbacks2;
import android.content.res.Configuration;
import android.graphics.Insets;
import android.graphics.Rect;
import android.os.Build;
import android.util.SparseArray;
import android.view.DragEvent;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewStructure;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.autofill.AutofillValue;
import android.window.BackEvent;
import android.window.OnBackAnimationCallback;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;
import android.widget.FrameLayout;

import androidx.annotation.RequiresApi;

import org.chromium.blink.mojom.ViewportFit;
import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;
import org.chromium.components.autofill.AutofillProvider;
import org.chromium.components.embedder_support.view.ContentView;
import org.chromium.components.embedder_support.view.ContentViewRenderView;
import org.chromium.content_public.browser.BackForwardTransitionAnimationManager;
import org.chromium.content_public.browser.GestureListenerManager;
import org.chromium.content_public.browser.GestureStateListener;
import org.chromium.content_public.browser.LoadCommittedDetails;
import org.chromium.content_public.browser.Page;
import org.chromium.content_public.browser.RenderWidgetHostView;
import org.chromium.content_public.browser.Visibility;
import org.chromium.content_public.browser.WebContents;
import org.chromium.content_public.browser.WebContentsAccessibility;
import org.chromium.content_public.browser.WebContentsObserver;
import org.chromium.ui.base.ActivityWindowAndroid;
import org.chromium.ui.base.EventForwarder;
import org.chromium.ui.base.IntentRequestTracker;
import org.chromium.ui.base.ViewAndroidDelegate;
import org.chromium.ui.mojom.VirtualKeyboardMode;

import java.lang.ref.WeakReference;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.function.Consumer;
import java.util.function.IntConsumer;

@NullMarked
public final class EngineView extends FrameLayout {
    private static final FrameLayout.LayoutParams FULL =
            new FrameLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT);
    private final ActivityWindowAndroid mWindow;
    private final ContentViewRenderView mSurface;
    private final Map<Long, ContentView> mPages = new HashMap<>();
    private final Map<Long, Fields> mFields = new HashMap<>();
    private final Activity mActivity;
    private final List<Long> mSeen = new ArrayList<>();
    private final ComponentCallbacks2 mMemory = new ComponentCallbacks2() {
        @Override
        public void onTrimMemory(int level) {
            if (level >= ComponentCallbacks2.TRIM_MEMORY_BACKGROUND) letGo(1);
        }
        @Override
        public void onLowMemory() {
            letGo(1);
        }
        @Override
        public void onConfigurationChanged(Configuration now) {}
    };
    private long mFront;
    private boolean mSmall;
    private final int[] mAt = new int[2];
    private Rect mSafe = new Rect();
    private int mKeys;
    private int mInset;
    private @Nullable OnBackInvokedCallback mBack;
    private boolean mBacks;
    private boolean mFull;
    private final Map<Long, Integer> mFits = new HashMap<>();
    private @Nullable Consumer<Boolean> mHeard;
    private int mWidth;
    private int mHeight;
    private int mBar;
    private int mBarAt;
    private int mBarColour = 0xffffffff;
    private boolean mShrinks = true;
    private boolean mTouched;
    private boolean mScrolls;
    private @Nullable IntConsumer mBarMoved;
    private final Runnable mSettle = this::settle;

    public EngineView(Activity activity) {
        super(activity);
        mActivity = activity;
        mWindow = new ActivityWindowAndroid(
                activity, true, IntentRequestTracker.createFromActivity(activity), null, true);
        mSurface = new ContentViewRenderView(activity);
        mSurface.onNativeLibraryLoaded(mWindow);
        mWindow.setAnimationPlaceholderView(mSurface.getSurfaceView());
        addView(mSurface, FULL);
        activity.getApplication().registerComponentCallbacks(mMemory);
    }

    public void letGo(int keep) {
        List<Long> hidden = new ArrayList<>(mSeen);
        hidden.remove(mFront);
        for (int i = 0; i < hidden.size() - keep; i++) Engine.act(hidden.get(i), Engine.UNLOAD);
    }

    private boolean tight() {
        ActivityManager.MemoryInfo now = new ActivityManager.MemoryInfo();
        mActivity.getSystemService(ActivityManager.class).getMemoryInfo(now);
        return now.lowMemory;
    }

    public void bar(int height, IntConsumer moved) {
        mBar = height;
        mBarMoved = moved;
        for (long tab : mPages.keySet()) Engine.bar(tab, height, true);
        showBar(false);
        WebContents page = mFront == 0 ? null : Engine.page(mFront);
        if (page != null) page.notifyBrowserControlsHeightChanged();
        post(() -> covers(true));
    }

    public int barHeight() {
        return mBar;
    }

    public void barColour(int colour) {
        if (mBarColour == colour) return;
        mBarColour = colour;
        if (mBar > 0 && !mFull) hang();
    }
    private void hang() {
        if (mFront != 0) Engine.hang(mFront, mBar + mBarAt, getWidth(), mBar, mBarColour);
    }

    public void showBar(boolean glides) {
        if (mFront != 0 && mBar > 0 && !mFull) Engine.barState(mFront, true, true, glides);
    }

    private void moved(int at) {
        if (mBar == 0 || mFull) return;
        mBarAt = Math.min(0, Math.max(-mBar, at));
        hang();
        if (mBarMoved != null) mBarMoved.accept(mBarAt);
        removeCallbacks(mSettle);
        postDelayed(mSettle, 100);
    }

    private void settle() {
        if (mTouched || mScrolls || mBar == 0 || mFull || mFront == 0
                || mBarAt != 0 && mBarAt != -mBar || mShrinks == (mBarAt == 0))
            return;
        mShrinks = mBarAt == 0;
        covers(true);
        Engine.bar(mFront, mBar, mShrinks);
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        int what = event.getActionMasked();
        if (what == MotionEvent.ACTION_DOWN) {
            mTouched = true;
            shift();
        } else if (what == MotionEvent.ACTION_UP || what == MotionEvent.ACTION_CANCEL) {
            mTouched = false;
            removeCallbacks(mSettle);
            postDelayed(mSettle, 100);
        }
        return super.dispatchTouchEvent(event);
    }

    @Override
    public boolean dispatchHoverEvent(MotionEvent event) {
        shift();
        return super.dispatchHoverEvent(event);
    }

    @Override
    public boolean dispatchDragEvent(DragEvent event) {
        shift();
        return super.dispatchDragEvent(event);
    }

    private void shift() {
        WebContents page = mBar == 0 || mFront == 0 ? null : Engine.page(mFront);
        EventForwarder to = page == null ? null : page.getEventForwarder();
        if (to != null) to.setCurrentTouchOffsetY(mFull ? 0 : -(mBar + mBarAt));
    }

    public int colour(long tab) {
        WebContents page = Engine.page(tab);
        if (page == null) return 0;
        int named = page.getThemeColor();
        return named != 0 ? named : page.getBackgroundColor();
    }

    public void show(long tab) {
        if (tab == mFront) return;
        WebContents page = Engine.page(tab);
        if (page == null) return;
        unfull();
        ContentView old = mPages.get(mFront);
        if (old != null) {
            removeView(old);
            Engine.act(mFront, Engine.HIDE);
        }
        ContentView view = mPages.get(tab);
        if (view == null) {
            view = ContentView.createContentView(getContext(), page);
            view.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_YES);
            Fields fields = new Fields(view);
            page.setDelegates(
                    "", fields, view, mWindow, WebContents.createDefaultInternalsHolder());

            WebContentsAccessibility reader = WebContentsAccessibility.fromWebContents(page);
            if (reader != null) reader.setIsAutoDisableAccessibilityCandidate(true);
            fields.mProvider =
                    new AutofillProvider(new WeakReference<>(mActivity), view, page, "Engine");
            Engine.autofill(tab);
            fields.mWatch = new WebContentsObserver(page) {
                @Override
                public void virtualKeyboardModeChanged(int mode) {
                    if (tab == mFront) post(() -> covers(true));
                }
                @Override
                public void primaryPageChanged(Page now) {
                    if (tab != mFront) return;
                    showBar(false);
                    post(() -> {
                        covers(true);
                        showBar(false);
                    });
                }
                @Override
                public void viewportFitChanged(int fit) {
                    mFits.put(tab, fit);
                    if (tab == mFront && mFull && mHeard != null) mHeard.accept(true);
                }
                @Override
                public void navigationEntryCommitted(LoadCommittedDetails details) {
                    post(EngineView.this::backs);
                }
            };
            GestureListenerManager moves = GestureListenerManager.fromWebContents(page);
            if (moves != null)
                moves.addListener(new GestureStateListener() {
                    @Override
                    public void onScrollStarted(int offset, int extent, boolean down) {
                        if (tab == mFront) mScrolls = true;
                    }
                    @Override
                    public void onScrollEnded(int offset, int extent) {
                        ends();
                    }
                    @Override
                    public void onFlingEndGesture(int offset, int extent) {
                        ends();
                    }

                    private void ends() {
                        if (tab != mFront) return;
                        mScrolls = false;
                        removeCallbacks(mSettle);
                        postDelayed(mSettle, 100);
                    }
                });
            page.setOverscrollRefreshHandler(new Pull(getContext(), this, tab));
            mFields.put(tab, fields);
            mPages.put(tab, view);
            if (mBar > 0) Engine.bar(tab, mBar, true);
        }
        mFront = tab;
        if (mBar > 0) {
            mShrinks = true;
            mScrolls = false;
            Engine.bar(tab, mBar, true);
            showBar(false);
            moved(0);
        }
        mSeen.remove(tab);
        mSeen.add(tab);
        if (tight()) letGo(2);
        addView(view, FULL);
        Engine.act(tab, Engine.SHOW);
        page.updateWebContentsVisibility(Visibility.VISIBLE);
        mSurface.setCurrentWebContents(page);
        view.requestFocus();
        covers(true);
        backs();
        if ((Engine.state(tab) & Engine.IS_CRASHED) != 0) Engine.act(tab, Engine.RELOAD);
    }

    @RequiresApi(34)
    private final class Back implements OnBackAnimationCallback {
        private @Nullable BackForwardTransitionAnimationManager mShows;
        private long mTab;

        @Override
        public void onBackStarted(BackEvent event) {
            end(false);
            mTab = mFront;
            WebContents page = Engine.page(mTab);
            int edge = event.getSwipeEdge();
            if (mFull || page == null || edge != BackEvent.EDGE_LEFT && edge != BackEvent.EDGE_RIGHT
                    || !BackForwardTransitionAnimationManager.shouldAnimateNavigationTransition(
                            false, edge))
                return;
            mShows = page.getBackForwardTransitionAnimationManager();
            if (mShows != null) mShows.onGestureStarted(event.getProgress(), edge, false);
        }

        @Override
        public void onBackProgressed(BackEvent event) {
            if (mShows != null && same()) mShows.onGestureProgressed(event.getProgress());
        }

        @Override
        public void onBackCancelled() {
            end(false);
        }

        @Override
        public void onBackInvoked() {
            if (!end(true)) goBack();
        }

        private boolean same() {
            WebContents page = mTab == mFront ? Engine.page(mTab) : null;
            return page != null && page.getBackForwardTransitionAnimationManager() == mShows;
        }

        private boolean end(boolean go) {
            BackForwardTransitionAnimationManager shows = mShows;
            boolean was = shows != null && same();
            mShows = null;
            if (shows == null || !was) return false;
            if (go)
                shows.onGestureInvoked();
            else
                shows.onGestureCancelled();
            return true;
        }
    }

    public void whenFull(Consumer<Boolean> heard) {
        mHeard = heard;
    }

    public boolean overCamera() {
        return mFull && mFits.getOrDefault(mFront, ViewportFit.AUTO) >= ViewportFit.COVER;
    }

    public void full(boolean on) {
        if (on == mFull) return;
        mFull = on;
        Window window = mActivity.getWindow();
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController bars = window.getInsetsController();
            if (bars != null) {
                bars.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                if (on)
                    bars.hide(WindowInsets.Type.systemBars());
                else
                    bars.show(WindowInsets.Type.systemBars());
            }
        } else {
            int hidden = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION;
            View all = window.getDecorView();
            all.setSystemUiVisibility(on ? all.getSystemUiVisibility() | hidden
                                         : all.getSystemUiVisibility() & ~hidden);
        }
        if (mBar > 0 && mFront != 0) {
            mShrinks = !on;
            if (on) Engine.hang(mFront, 0, 0, 0, 0);
            Engine.bar(mFront, on ? 0 : mBar, !on);
            Engine.barState(mFront, !on, !on, false);
            if (!on) moved(0);
        }
        if (mHeard != null) mHeard.accept(on);
        backs();
        post(() -> covers(true));
    }

    private void unfull() {
        if (!mFull) return;
        Engine.act(mFront, Engine.EXIT_FULLSCREEN);
        full(false);
    }

    private void backs() {
        if (Build.VERSION.SDK_INT < 33) return;
        boolean can = mFront != 0 && (mFull || (Engine.state(mFront) & Engine.CAN_GO_BACK) != 0);
        if (can == mBacks) return;
        mBacks = can;
        if (mBack == null) mBack = Build.VERSION.SDK_INT >= 34 ? new Back() : this::goBack;
        if (can)
            mActivity.getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                    OnBackInvokedDispatcher.PRIORITY_DEFAULT, mBack);
        else
            mActivity.getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback(mBack);
    }

    public boolean goBack() {
        if (mFull)
            unfull();
        else if ((Engine.state(mFront) & Engine.CAN_GO_BACK) != 0)
            Engine.act(mFront, Engine.BACK);
        else
            return false;
        return true;
    }

    public void small(boolean on) {
        if (on == mSmall) return;
        mSmall = on;
        FrameLayout.LayoutParams size = on
                ? new FrameLayout.LayoutParams(mWidth, mHeight, Gravity.TOP | Gravity.START)
                : FULL;
        mSurface.setLayoutParams(size);
        ContentView page = mPages.get(mFront);
        if (page != null) page.setLayoutParams(size);
        refit();
    }

    public void refit() {
        Engine.floatSize(mFront, mSmall ? getWidth() : 0, mSmall ? getHeight() : 0);
    }

    private void covers(boolean again) {
        WebContents page = mFront == 0 ? null : Engine.page(mFront);
        WindowInsets all = getRootWindowInsets();
        if (page == null || all == null || Build.VERSION.SDK_INT < 30 || getHeight() == 0) return;
        getLocationInWindow(mAt);
        View root = getRootView();
        int bottom = mAt[1] + getHeight();
        int keys = mSmall ? 0
                          : Math.max(0,
                                    bottom - root.getHeight()
                                            + all.getInsets(WindowInsets.Type.ime()).bottom);
        if (all.getInsets(WindowInsets.Type.ime()).bottom == 0) keys = 0;
        Insets over = mSmall
                ? Insets.NONE
                : all.getInsets(WindowInsets.Type.displayCutout() | WindowInsets.Type.systemBars());
        float point = getResources().getDisplayMetrics().density;
        Rect safe = new Rect(dips(over.left - mAt[0], point), dips(over.top - mAt[1], point),
                dips(mAt[0] + getWidth() - root.getWidth() + over.right, point),
                keys > 0 ? 0 : dips(bottom - root.getHeight() + over.bottom, point));
        if (again || !safe.equals(mSafe)) {
            mSafe = safe;
            page.setDisplayCutoutSafeArea(safe);
        }
        int bar = mFull || mSmall || !mShrinks ? 0 : mBar;
        if (!again && keys == mKeys && mBar == 0) return;
        boolean opens = keys > mKeys;
        mKeys = keys;
        int mode = mFull ? VirtualKeyboardMode.RESIZES_VISUAL : page.getVirtualKeyboardMode();
        Engine.keyboard(mFront, getWidth(), getHeight(), keys);
        if (!mSmall)
            page.setSize(getWidth(),
                    getHeight() - bar - (mode == VirtualKeyboardMode.RESIZES_CONTENT ? keys : 0));
        mInset = mode == VirtualKeyboardMode.RESIZES_CONTENT
                        || mode == VirtualKeyboardMode.OVERLAYS_CONTENT
                ? 0
                : keys;
        RenderWidgetHostView view = page.getRenderWidgetHostView();
        if (view != null) view.onViewportInsetBottomChanged();
        if (opens && mode != VirtualKeyboardMode.OVERLAYS_CONTENT)
            page.scrollFocusedEditableNodeIntoView();
    }

    private static int dips(int pixels, float point) {
        return Math.max(0, (int) Math.ceil(pixels / point));
    }

    @Override
    public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        post(() -> covers(false));
        return super.onApplyWindowInsets(insets);
    }

    @Override
    protected void onLayout(boolean changed, int left, int top, int right, int bottom) {
        super.onLayout(changed, left, top, right, bottom);
        if (changed) post(() -> covers(false));
    }

    public SurfaceView surface() {
        return mSurface.getSurfaceView();
    }

    @Override
    protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        super.onSizeChanged(width, height, oldWidth, oldHeight);
        if (mSmall) {
            refit();
        } else {
            mWidth = width;
            mHeight = height;
        }
    }

    public void drop(long tab) {
        if (tab == mFront) full(false);
        mSeen.remove(tab);
        mFits.remove(tab);
        ContentView view = mPages.remove(tab);
        if (view != null) removeView(view);
        Fields fields = mFields.remove(tab);
        if (fields != null) fields.end();
        if (mFront == tab) mFront = 0;
        backs();
    }

    private final class Fields extends ViewAndroidDelegate {
        private @Nullable AutofillProvider mProvider;
        private @Nullable WebContentsObserver mWatch;

        Fields(ViewGroup view) {
            super(view);
        }

        @Override
        protected int getViewportInsetBottom() {
            return mFields.get(mFront) == this ? mInset : 0;
        }
        @Override
        public void onControlsChanged(
                int top, int content, int least, int bottom, int leastBottom) {
            if (mFields.get(mFront) == this) moved(top);
        }
        @Override
        public boolean providesAutofillStructure() {
            return mProvider != null;
        }
        @Override
        public void onProvideAutofillVirtualStructure(ViewStructure structure, int flags) {
            if (mProvider != null) mProvider.onProvideAutoFillVirtualStructure(structure, flags);
        }
        @Override
        public void autofill(SparseArray<AutofillValue> values) {
            if (mProvider != null) mProvider.autofill(values);
        }

        void end() {
            if (mProvider != null) mProvider.destroy();
            mProvider = null;
            if (mWatch != null) mWatch.observe(null);
            mWatch = null;
        }
    }

    public void destroy() {
        mActivity.getApplication().unregisterComponentCallbacks(mMemory);
        full(false);
        mFront = 0;
        backs();
        for (Fields fields : mFields.values()) fields.end();
        mFields.clear();
        mSurface.destroy();
        mWindow.destroy();
    }
}

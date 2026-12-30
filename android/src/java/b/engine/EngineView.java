package b.engine;

import android.app.Activity;
import android.util.SparseArray;
import android.view.Gravity;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewStructure;
import android.view.autofill.AutofillValue;
import android.widget.FrameLayout;

import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;
import org.chromium.components.autofill.AutofillProvider;
import org.chromium.components.embedder_support.view.ContentView;
import org.chromium.components.embedder_support.view.ContentViewRenderView;
import org.chromium.content_public.browser.Visibility;
import org.chromium.content_public.browser.WebContents;
import org.chromium.content_public.browser.WebContentsAccessibility;
import org.chromium.ui.base.ActivityWindowAndroid;
import org.chromium.ui.base.IntentRequestTracker;
import org.chromium.ui.base.ViewAndroidDelegate;

import java.lang.ref.WeakReference;
import java.util.HashMap;
import java.util.Map;

@NullMarked
public final class EngineView extends FrameLayout {
    private static final FrameLayout.LayoutParams FULL =
            new FrameLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT);
    private final ActivityWindowAndroid mWindow;
    private final ContentViewRenderView mSurface;
    private final Map<Long, ContentView> mPages = new HashMap<>();
    private final Map<Long, Fields> mFields = new HashMap<>();
    private final Activity mActivity;
    private long mFront;
    private boolean mSmall;
    private int mWidth;
    private int mHeight;

    public EngineView(Activity activity) {
        super(activity);
        mActivity = activity;
        mWindow = new ActivityWindowAndroid(
                activity, true, IntentRequestTracker.createFromActivity(activity), null, true);
        mSurface = new ContentViewRenderView(activity);
        mSurface.onNativeLibraryLoaded(mWindow);
        mWindow.setAnimationPlaceholderView(mSurface.getSurfaceView());
        addView(mSurface, FULL);
    }

    public void show(long tab) {
        if (tab == mFront) return;
        WebContents page = Engine.page(tab);
        if (page == null) return;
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
            mFields.put(tab, fields);
            mPages.put(tab, view);
        }
        mFront = tab;
        addView(view, FULL);
        Engine.act(tab, Engine.SHOW);
        page.updateWebContentsVisibility(Visibility.VISIBLE);
        mSurface.setCurrentWebContents(page);
        view.requestFocus();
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
        ContentView view = mPages.remove(tab);
        if (view != null) removeView(view);
        Fields fields = mFields.remove(tab);
        if (fields != null) fields.end();
        if (mFront == tab) mFront = 0;
    }

    private static final class Fields extends ViewAndroidDelegate {
        private @Nullable AutofillProvider mProvider;

        Fields(ViewGroup view) {
            super(view);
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
        }
    }

    public void destroy() {
        for (Fields fields : mFields.values()) fields.end();
        mFields.clear();
        mSurface.destroy();
        mWindow.destroy();
    }
}

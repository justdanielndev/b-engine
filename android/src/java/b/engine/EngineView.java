package b.engine;

import android.app.Activity;
import android.widget.FrameLayout;

import org.chromium.build.annotations.NullMarked;
import org.chromium.components.embedder_support.view.ContentView;
import org.chromium.components.embedder_support.view.ContentViewRenderView;
import org.chromium.content_public.browser.Visibility;
import org.chromium.content_public.browser.WebContents;
import org.chromium.ui.base.ActivityWindowAndroid;
import org.chromium.ui.base.IntentRequestTracker;
import org.chromium.ui.base.ViewAndroidDelegate;

import java.util.HashMap;
import java.util.Map;

@NullMarked
public final class EngineView extends FrameLayout {
    private static final FrameLayout.LayoutParams FULL =
            new FrameLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT);
    private final ActivityWindowAndroid mWindow;
    private final ContentViewRenderView mSurface;
    private final Map<Long, ContentView> mPages = new HashMap<>();
    private long mFront;

    public EngineView(Activity activity) {
        super(activity);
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
            page.setDelegates("", ViewAndroidDelegate.createBasicDelegate(view), view, mWindow,
                    WebContents.createDefaultInternalsHolder());
            mPages.put(tab, view);
        }
        mFront = tab;
        addView(view, FULL);
        Engine.act(tab, Engine.SHOW);
        page.updateWebContentsVisibility(Visibility.VISIBLE);
        mSurface.setCurrentWebContents(page);
        view.requestFocus();
    }

    public void drop(long tab) {
        ContentView view = mPages.remove(tab);
        if (view != null) removeView(view);
        if (mFront == tab) mFront = 0;
    }

    public void destroy() {
        mSurface.destroy();
        mWindow.destroy();
    }
}

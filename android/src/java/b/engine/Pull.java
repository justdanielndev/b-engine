package b.engine;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.ContextThemeWrapper;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.View;
import android.view.animation.OvershootInterpolator;
import android.widget.FrameLayout;

import androidx.graphics.shapes.Morph;
import androidx.graphics.shapes.Shapes_androidKt;

import com.google.android.material.color.MaterialColors;
import com.google.android.material.loadingindicator.LoadingIndicator;
import com.google.android.material.shape.MaterialShapes;

import b.engine.look.R;

import org.chromium.build.annotations.NullMarked;
import org.chromium.ui.OverscrollAction;
import org.chromium.ui.OverscrollActivationStatus;
import org.chromium.ui.OverscrollRefreshHandler;

@NullMarked
final class Pull implements OverscrollRefreshHandler {
    private static final int SIZE = 48, SHAPE = 38, FAR = 80, LEAST = 650, MOST = 7500;
    private final EngineView mOver;
    private final FrameLayout mBoth;
    private final Burst mBurst;
    private final LoadingIndicator mLoads;
    private final long mTab;
    private final float mPoint;
    private float mPulled;
    private boolean mPulls;
    private boolean mEnough;
    private boolean mOff;
    private long mBegan;

    Pull(Context plain, EngineView over, long tab) {
        Context context = new ContextThemeWrapper(
                plain, R.style.Theme_Material3Expressive_DynamicColors_DayNight_NoActionBar);
        mOver = over;
        mTab = tab;
        mPoint = context.getResources().getDisplayMetrics().density;
        int size = Math.round(SIZE * mPoint),
            ground = MaterialColors.getColor(context, R.attr.colorPrimaryContainer, 0xffffffff),
            ink = MaterialColors.getColor(context, R.attr.colorOnPrimaryContainer, 0xff000000);
        mBurst = new Burst(context, ground, ink, SHAPE * mPoint);
        mLoads = new LoadingIndicator(context);
        mLoads.setContainerWidth(size);
        mLoads.setContainerHeight(size);
        mLoads.setIndicatorSize(Math.round(SHAPE * mPoint));
        mLoads.setContainerColor(ground);
        mLoads.setIndicatorColor(ink);
        mLoads.setVisibility(View.INVISIBLE);
        mBoth = new FrameLayout(context);
        mBoth.addView(mBurst, new FrameLayout.LayoutParams(size, size, Gravity.CENTER));
        mBoth.addView(mLoads, new FrameLayout.LayoutParams(size, size, Gravity.CENTER));
    }

    @Override
    public boolean start(int type, int edge) {
        if (type != OverscrollAction.PULL_TO_REFRESH || mOff || mBegan != 0) return false;
        mPulls = true;
        mEnough = false;
        mPulled = 0;
        mBoth.animate().cancel();
        mBoth.setAlpha(1);
        mLoads.setVisibility(View.INVISIBLE);
        mBurst.setVisibility(View.VISIBLE);
        if (mBoth.getParent() == null) {
            int size = Math.round(SIZE * mPoint);
            mOver.addView(mBoth,
                    new FrameLayout.LayoutParams(
                            size, size, Gravity.TOP | Gravity.CENTER_HORIZONTAL));
        }
        place();
        return true;
    }

    @Override
    public void pull(float x, float y) {
        if (!mPulls) return;
        mPulled = Math.max(0, mPulled + y);
        place();
    }

    private void place() {
        float way = mPulled * 0.5f / (FAR * mPoint), over = Math.min(Math.max(way - 1, 0), 2),
              at = Math.min(way, 1) + over - over * over / 4;
        mBoth.setTranslationY(mOver.barHeight() + (at * FAR - SIZE) * mPoint);
        mBurst.set(Math.min(way, 1), way);
        boolean enough = way >= 1;
        if (enough != mEnough) {
            mEnough = enough;
            mBoth.performHapticFeedback(enough
                            ? HapticFeedbackConstants.GESTURE_THRESHOLD_ACTIVATE
                            : HapticFeedbackConstants.GESTURE_THRESHOLD_DEACTIVATE);
        }
    }

    @Override
    public void release(int status) {
        if (!mPulls) return;
        mPulls = false;
        if (status != OverscrollActivationStatus.FORCE_ACTIVATION
                && !(status == OverscrollActivationStatus.ALLOW_ACTIVATION && mEnough)) {
            leave();
            return;
        }
        mBegan = System.currentTimeMillis();
        mBurst.setVisibility(View.INVISIBLE);
        mLoads.setVisibility(View.VISIBLE);
        mBoth.animate()
                .translationY(mOver.barHeight() + (FAR - SIZE) * mPoint)
                .setInterpolator(new OvershootInterpolator(1.2f))
                .setDuration(300)
                .start();
        Engine.act(mTab, Engine.RELOAD);
        mBoth.postDelayed(this::look, LEAST);
    }

    private void look() {
        if ((Engine.state(mTab) & Engine.IS_LOADING) != 0
                && System.currentTimeMillis() - mBegan < MOST) {
            mBoth.postDelayed(this::look, 100);
            return;
        }
        mBegan = 0;
        leave();
    }

    private void leave() {
        mBoth.animate()
                .translationY(mOver.barHeight() - SIZE * mPoint)
                .setInterpolator(null)
                .setDuration(200)
                .withEndAction(() -> {
                    if (!mPulls && mBegan == 0) mOver.removeView(mBoth);
                })
                .start();
    }

    @Override
    public void reset() {
        if (!mPulls) return;
        mPulls = false;
        leave();
    }

    @Override
    public void setEnabled(boolean enabled) {
        mOff = !enabled;
        if (mOff) reset();
    }

    private static final class Burst extends View {
        private final Morph mMorph = new Morph(MaterialShapes.CIRCLE, MaterialShapes.SOFT_BURST);
        private final Path mPath = new Path();
        private final Matrix mMatrix = new Matrix();
        private final Paint mGround = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint mInk = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final float mSize;
        private final float[] mBounds = new float[4];
        private float mShape;
        private float mTurn;

        Burst(Context context, int ground, int ink, float size) {
            super(context);
            mGround.setColor(ground);
            mInk.setColor(ink);
            mSize = size;
            mMorph.calculateMaxBounds(mBounds);
        }

        void set(float shape, float turn) {
            mShape = shape;
            mTurn = turn;
            invalidate();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float half = getWidth() / 2f,
                  scale = mSize / Math.max(mBounds[2] - mBounds[0], mBounds[3] - mBounds[1]);
            canvas.drawCircle(half, half, half, mGround);
            mPath.rewind();
            Shapes_androidKt.toPath(mMorph, mShape, mPath);
            mMatrix.setTranslate(-(mBounds[0] + mBounds[2]) / 2, -(mBounds[1] + mBounds[3]) / 2);
            mMatrix.postScale(scale, scale);
            mMatrix.postRotate(-180 * mTurn);
            mMatrix.postTranslate(half, half);
            mPath.transform(mMatrix);
            canvas.drawPath(mPath, mInk);
        }
    }
}

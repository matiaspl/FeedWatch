// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.view.base;

import android.graphics.SurfaceTexture;
import android.opengl.GLES11Ext;
import android.opengl.GLES20;
import android.view.Surface;
import java.util.concurrent.atomic.AtomicBoolean;

/** One codec output per stream generation. Only the GL thread latches frames. */
public final class DecoderSurface {
    final int width, height;
    final boolean alpha;
    volatile boolean fullColorRange;
    final AtomicBoolean available = new AtomicBoolean();
    final float[] matrix = new float[16];
    private final Runnable redraw;
    private SurfaceTexture texture;
    private int id;
    private boolean closed;
    public volatile Surface surface;

    public DecoderSurface(int width, int height, boolean alpha, Runnable redraw) {
        this.width = width;
        this.height = height;
        this.alpha = alpha;
        this.redraw = redraw;
    }

    public void setFullColorRange(boolean fullColorRange) {
        this.fullColorRange = fullColorRange;
    }

    synchronized boolean latch() {
        if (closed) return false;
        if (texture == null) {
            int[] ids = new int[1];
            GLES20.glGenTextures(1, ids, 0);
            id = ids[0];
            bind();
            texture = new SurfaceTexture(id);
            texture.setOnFrameAvailableListener(t -> {
                if (surface != null) {
                    available.set(true);
                    redraw.run();
                }
            });
            surface = new Surface(texture);
        }
        if (!available.getAndSet(false)) return false;
        texture.updateTexImage();
        texture.getTransformMatrix(matrix);
        return true;
    }

    void bind() {
        GLES20.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, id);
    }

    synchronized void release(boolean contextLost) {
        if (!contextLost) closed = true;
        if (surface != null) {
            surface.release();
            surface = null;
            texture.setOnFrameAvailableListener(null);
            texture.release();
            texture = null;
            if (!contextLost) GLES20.glDeleteTextures(1, new int[]{id}, 0);
        }
        available.set(false);
    }
}

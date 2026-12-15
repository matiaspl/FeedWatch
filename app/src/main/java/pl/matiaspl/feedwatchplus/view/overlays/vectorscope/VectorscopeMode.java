// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus.view.overlays.vectorscope;

import androidx.annotation.StringRes;
import pl.matiaspl.feedwatchplus.R;

/**
 * How the vectorscope draws its trace: in the color each point stands for, or white.
 */
public enum VectorscopeMode {

    COLOR(R.string.vectorscope_mode_color),
    WHITE(R.string.vectorscope_mode_white);

    @StringRes
    private final int label;

    VectorscopeMode(@StringRes int label) {
        this.label = label;
    }

    @StringRes
    public int getLabel() {
        return label;
    }
}

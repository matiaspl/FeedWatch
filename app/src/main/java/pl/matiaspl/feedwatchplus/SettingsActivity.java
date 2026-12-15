// Modified for FeedWatch+ by the matiaspl fork (application and package identity).
package pl.matiaspl.feedwatchplus;

import java.util.ArrayList;
import java.util.regex.Pattern;

import android.os.Bundle;
import android.text.Editable;
import android.text.TextWatcher;
import android.view.KeyEvent;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.inputmethod.EditorInfo;
import android.widget.Button;
import android.widget.CompoundButton;
import android.widget.EditText;
import android.widget.TextView;
import androidx.annotation.NonNull;
import androidx.annotation.VisibleForTesting;
import androidx.appcompat.app.AppCompatActivity;
import com.google.android.material.appbar.MaterialToolbar;
import com.google.android.material.button.MaterialButtonToggleGroup;
import com.google.android.material.textfield.TextInputLayout;
import pl.matiaspl.feedwatchplus.ndi.NdiSource;
import pl.matiaspl.feedwatchplus.settings.SettingsStore;
import pl.matiaspl.feedwatchplus.view.SystemInsets;

public class SettingsActivity extends AppCompatActivity {

    private static final String STATE_OMT_SELECTED = "omtSelected";
    private static final String STATE_ADDITIONAL_SOURCES = "additionalSources";

    // four numbers from 0 to 255, separated by dots
    private static final Pattern IPV4_ADDRESS = Pattern.compile(
            "^((25[0-5]|2[0-4]\\d|1\\d\\d|[1-9]?\\d)\\.){3}(25[0-5]|2[0-4]\\d|1\\d\\d|[1-9]?\\d)$");

    // a host name or IPv4 address, optionally with a port from 1 to 65535
    private static final Pattern ENDPOINT = Pattern.compile(
            "^[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?(\\.[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?)*"
                    + "(:(6553[0-5]|655[0-2]\\d|65[0-4]\\d{2}|6[0-4]\\d{3}|[1-5]\\d{4}|[1-9]\\d{0,3}))?$");

    ViewGroup additionalSourcesList;

    View additionalSourcesEmpty;

    TextInputLayout additionalSourceInputLayout;

    EditText additionalSourceInput;

    private MaterialButtonToggleGroup additionalSourceProtocol;

    // edited here and stored with the other settings on save
    private ArrayList<String> additionalSources;

    CompoundButton viewerModeEnabledSwitch;

    TextView defaultSourceSummary;

    View defaultSourceRemoveButton;

    private SettingsStore settingsStore;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_settings);
        ((FeedWatchApplication) getApplication()).controlApi.configure(this);
        SystemInsets.padForSystemBars(findViewById(android.R.id.content));

        MaterialToolbar toolbar = findViewById(R.id.toolbar);
        toolbar.setNavigationOnClickListener(v -> finish());

        additionalSourcesList = findViewById(R.id.additionalSourcesList);
        additionalSourcesEmpty = findViewById(R.id.additionalSourcesEmpty);
        additionalSourceInputLayout = findViewById(R.id.additionalSourceInputLayout);
        additionalSourceInput = findViewById(R.id.additionalSourceInput);
        additionalSourceProtocol = findViewById(R.id.additionalSourceProtocol);
        if (savedInstanceState != null && savedInstanceState.getBoolean(STATE_OMT_SELECTED)) {
            additionalSourceProtocol.check(R.id.additionalSourceOmt);
        }
        viewerModeEnabledSwitch = findViewById(R.id.viewerMode);
        defaultSourceSummary = findViewById(R.id.defaultSourceSummary);
        defaultSourceRemoveButton = findViewById(R.id.defaultSourceRemove);

        // the whole row toggles the switch
        findViewById(R.id.viewerModeRow).setOnClickListener(v -> viewerModeEnabledSwitch.toggle());
        settingsStore = new SettingsStore();

        ArrayList<String> restoredSources = savedInstanceState != null
                ? savedInstanceState.getStringArrayList(STATE_ADDITIONAL_SOURCES)
                : null;
        additionalSources = restoredSources != null
                ? restoredSources
                : new ArrayList<>(settingsStore.getAdditionalSourceList());
        bindAdditionalSources();

        additionalSourceProtocol.addOnButtonCheckedListener((group, checkedId, checked) ->
                additionalSourceInputLayout.setError(null));
        findViewById(R.id.additionalSourceAdd).setOnClickListener(v -> addAdditionalSource());
        additionalSourceInput.setOnEditorActionListener((v, actionId, event) -> {
            // Done on the soft keyboard, or Enter on a hardware keyboard
            boolean enter = event != null && event.getKeyCode() == KeyEvent.KEYCODE_ENTER
                    && event.getAction() == KeyEvent.ACTION_DOWN;
            if (actionId == EditorInfo.IME_ACTION_DONE || enter) {
                addAdditionalSource();
                return true;
            }
            return false;
        });
        additionalSourceInput.addTextChangedListener(new TextWatcher() {

            @Override
            public void beforeTextChanged(CharSequence text, int start, int count, int after) {
            }

            @Override
            public void onTextChanged(CharSequence text, int start, int before, int count) {
                // the error is about the old input
                additionalSourceInputLayout.setError(null);
            }

            @Override
            public void afterTextChanged(Editable text) {}
        });

        // removed right away, the source may not be in the list to remove it there
        defaultSourceRemoveButton.setOnClickListener(v -> {
            settingsStore.clearDefaultSource();
            bindDefaultSource();
        });

        Button button = findViewById(R.id.saveBtn);
        button.setOnClickListener((View v) -> {
            // an address typed but not added yet is saved too, a wrong one keeps the screen open
            if (additionalSourceInput.length() > 0 && !addAdditionalSource()) {
                return;
            }
            this.settingsStore.setAdditionalSourceList(additionalSources);
            this.settingsStore.setViewerModeEnabled(viewerModeEnabledSwitch.isChecked());
            finish();
        });
    }

    @Override
    protected void onResume() {
        super.onResume();
        this.viewerModeEnabledSwitch.setChecked(settingsStore.isViewerModeEnabled());
        bindDefaultSource();
    }

    @Override
    protected void onSaveInstanceState(@NonNull Bundle outState) {
        super.onSaveInstanceState(outState);
        outState.putBoolean(STATE_OMT_SELECTED, additionalSourceProtocol.getCheckedButtonId() == R.id.additionalSourceOmt);
        outState.putStringArrayList(STATE_ADDITIONAL_SOURCES, additionalSources);
    }

    @VisibleForTesting
    static boolean validEndpoint(String address, boolean omt) {
        if (omt && !address.contains(":")) return false;
        String host = address.split(":", 2)[0];
        return ENDPOINT.matcher(address).matches()
                && (!host.matches("[0-9.]+") || IPV4_ADDRESS.matcher(host).matches());
    }

    /**
     * Adds the typed address to the list, or shows why it can't be added.
     *
     * @return whether the address was added
     */
    private boolean addAdditionalSource() {
        String address = additionalSourceInput.getText().toString().trim();

        boolean omt = additionalSourceProtocol.getCheckedButtonId() == R.id.additionalSourceOmt;
        if (!validEndpoint(address, omt)) {
            additionalSourceInputLayout.setError(getString(omt
                    ? R.string.settings_additional_source_invalid_omt
                    : R.string.settings_additional_source_invalid));
            return false;
        }
        String entry = omt ? NdiSource.MANUAL_OMT_PREFIX + address : address;
        if (additionalSources.contains(entry)) {
            additionalSourceInputLayout.setError(getString(R.string.settings_additional_source_duplicate));
            return false;
        }

        additionalSources.add(entry);
        additionalSourceInput.setText(null);
        additionalSourceInputLayout.setError(null);
        bindAdditionalSources();
        return true;
    }

    private void bindAdditionalSources() {
        additionalSourcesList.removeAllViews();
        LayoutInflater inflater = getLayoutInflater();

        for (String entry : additionalSources) {
            boolean omt = entry.startsWith(NdiSource.MANUAL_OMT_PREFIX);
            String address = omt ? entry.substring(NdiSource.MANUAL_OMT_PREFIX.length()) : entry;
            View row = inflater.inflate(R.layout.item_additional_source, additionalSourcesList, false);
            ((TextView) row.findViewById(R.id.additionalSourceAddress)).setText(address);
            ((TextView) row.findViewById(R.id.additionalSourceBadge)).setText(
                    omt ? R.string.badge_omt : R.string.badge_ndi);
            row.findViewById(R.id.additionalSourceRemove).setOnClickListener(v -> {
                additionalSources.remove(entry);
                bindAdditionalSources();
            });
            additionalSourcesList.addView(row);
        }

        additionalSourcesEmpty.setVisibility(additionalSources.isEmpty() ? View.VISIBLE : View.GONE);
    }

    private void bindDefaultSource() {
        boolean hasDefault = settingsStore.getDefaultSourceKey() != null;
        String label = settingsStore.getDefaultSourceLabel();
        defaultSourceSummary.setText(hasDefault
                ? getString(R.string.settings_default_source_summary, label != null ? label : "")
                : getString(R.string.settings_default_source_none));
        defaultSourceRemoveButton.setVisibility(hasDefault ? View.VISIBLE : View.GONE);
    }
}

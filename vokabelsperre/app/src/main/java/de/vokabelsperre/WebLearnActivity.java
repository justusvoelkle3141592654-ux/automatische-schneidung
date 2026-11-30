package de.vokabelsperre;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.os.Bundle;
import android.view.ViewGroup;
import android.webkit.CookieManager;
import android.webkit.JavascriptInterface;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * Variante B: Die Phase6-Webseite läuft in dieser App. Du meldest dich dort selbst an.
 * Die App liest den sichtbaren Seitentext und die angeklickten Buttons mit (Quelle "web").
 * Es wird keine Phase6-Schnittstelle direkt aufgerufen.
 */
public class WebLearnActivity extends Activity {

    private WebView web;
    private TextView bar;
    private final Runnable refresh = () -> runOnUiThread(this::updateBar);

    // Hängt einen Klick-Listener an und meldet den Seitentext regelmäßig.
    private static final String JS =
            "(function(){if(window.__vsInit)return;window.__vsInit=1;"
            + "function lbl(el){for(var i=0;i<5&&el;i++){"
            + "var t=(el.innerText||el.value||(el.getAttribute&&el.getAttribute('aria-label'))||'').trim();"
            + "if(t&&t.length<=120)return t;el=el.parentElement;}return '';}"
            + "document.addEventListener('click',function(e){var t=lbl(e.target);"
            + "if(t){try{VS.screen(document.body.innerText.substring(0,20000));}catch(x){}VS.click(t);}},true);"
            + "setInterval(function(){try{VS.screen(document.body?document.body.innerText.substring(0,20000):'');}catch(x){}},1500);"
            + "})();";

    @SuppressLint({"SetJavaScriptEnabled", "AddJavascriptInterface"})
    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setFitsSystemWindows(true);

        bar = new TextView(this);
        int pad = Ui.dp(this, 8);
        bar.setPadding(pad * 2, pad, pad * 2, pad);
        bar.setTextSize(15);
        col.addView(bar, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        web = new WebView(this);
        col.addView(web, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        setContentView(col);

        WebSettings ws = web.getSettings();
        ws.setJavaScriptEnabled(true);
        ws.setDomStorageEnabled(true);
        ws.setDatabaseEnabled(true);
        CookieManager.getInstance().setAcceptCookie(true);
        CookieManager.getInstance().setAcceptThirdPartyCookies(web, true);

        web.addJavascriptInterface(new Bridge(), "VS");
        web.setWebChromeClient(new WebChromeClient());
        web.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                return false; // alles in dieser Ansicht öffnen
            }

            @Override
            public void onPageFinished(WebView view, String url) {
                view.evaluateJavascript(JS, null);
            }
        });

        if (b != null) web.restoreState(b);
        else web.loadUrl(Store.get(this).webUrl());
    }

    private final class Bridge {
        @JavascriptInterface
        public void click(String label) {
            Store.get(WebLearnActivity.this).onClick(Store.SRC_WEB, label);
        }

        @JavascriptInterface
        public void screen(String text) {
            Store.get(WebLearnActivity.this).onScreen(Store.SRC_WEB, text);
        }
    }

    private void updateBar() {
        Store s = Store.get(this);
        String t = "Heute: " + s.progress() + " / " + s.goal();
        if (!s.sourceEnabled(Store.SRC_WEB)) t += "  (Web-Zählung ist in den Einstellungen aus)";
        else if (s.goalReached()) t += "  – Ziel erreicht ✓";
        bar.setText(t);
    }

    @Override
    protected void onResume() {
        super.onResume();
        Store.get(this).addListener(refresh);
        updateBar();
    }

    @Override
    protected void onPause() {
        super.onPause();
        Store.get(this).removeListener(refresh);
        CookieManager.getInstance().flush();
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        web.saveState(out);
    }

    @Override
    public void onBackPressed() {
        if (web.canGoBack()) web.goBack();
        else super.onBackPressed();
    }

    @Override
    protected void onDestroy() {
        web.destroy();
        super.onDestroy();
    }
}

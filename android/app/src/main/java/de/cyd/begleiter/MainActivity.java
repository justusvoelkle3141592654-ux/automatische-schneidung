package de.cyd.begleiter;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.net.nsd.NsdManager;
import android.net.nsd.NsdServiceInfo;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

/**
 * Begleit-App fuer den CYD: zeigt die Begleit-Oberflaeche (assets/index.html)
 * und sucht den CYD im Heimnetz (mDNS-Dienst "cyd", _http._tcp). Sobald er
 * gefunden ist, bekommt die Oberflaeche seine Adresse (setCydHost).
 */
public class MainActivity extends Activity {
    private WebView web;
    private NsdManager nsd;
    private NsdManager.DiscoveryListener discovery;
    private WifiManager.MulticastLock lock;
    private String foundHost;
    private boolean pageReady;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        web = new WebView(this);
        setContentView(web);
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);
        s.setAllowFileAccess(true);
        s.setAllowUniversalAccessFromFileURLs(true);
        s.setMixedContentMode(WebSettings.MIXED_CONTENT_ALWAYS_ALLOW);
        web.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest r) {
                Uri u = r.getUrl();
                if ("file".equals(u.getScheme())) return false;
                startActivity(new Intent(Intent.ACTION_VIEW, u));  // externe Links im Browser
                return true;
            }

            @Override
            public void onPageFinished(WebView v, String url) {
                pageReady = true;
                pushHost();
            }
        });
        web.loadUrl("file:///android_asset/index.html");
        startDiscovery();
    }

    private void pushHost() {
        if (!pageReady || foundHost == null) return;
        final String js = "window.setCydHost && window.setCydHost('" + foundHost.replace("'", "") + "')";
        runOnUiThread(() -> web.evaluateJavascript(js, null));
    }

    private void startDiscovery() {
        try {
            WifiManager wm = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
            if (wm != null) {
                lock = wm.createMulticastLock("cyd");
                lock.setReferenceCounted(false);
                lock.acquire();
            }
            nsd = (NsdManager) getSystemService(Context.NSD_SERVICE);
            discovery = new NsdManager.DiscoveryListener() {
                @Override public void onStartDiscoveryFailed(String t, int e) {}
                @Override public void onStopDiscoveryFailed(String t, int e) {}
                @Override public void onDiscoveryStarted(String t) {}
                @Override public void onDiscoveryStopped(String t) {}
                @Override public void onServiceLost(NsdServiceInfo i) {}

                @Override
                public void onServiceFound(NsdServiceInfo info) {
                    String n = info.getServiceName();
                    if (n == null || !n.toLowerCase().startsWith("cyd")) return;
                    nsd.resolveService(info, new NsdManager.ResolveListener() {
                        @Override public void onResolveFailed(NsdServiceInfo i, int e) {}

                        @Override
                        public void onServiceResolved(NsdServiceInfo i) {
                            if (i.getHost() == null) return;
                            String h = i.getHost().getHostAddress();
                            if (i.getPort() != 80 && i.getPort() > 0) h += ":" + i.getPort();
                            foundHost = h;
                            pushHost();
                        }
                    });
                }
            };
            nsd.discoverServices("_http._tcp.", NsdManager.PROTOCOL_DNS_SD, discovery);
        } catch (Exception ignored) {
            // ohne Suche weiter: Adresse kann in der App eingetragen werden
        }
    }

    @Override
    public void onBackPressed() {
        if (web.canGoBack()) web.goBack();
        else super.onBackPressed();
    }

    @Override
    protected void onDestroy() {
        try { if (nsd != null && discovery != null) nsd.stopServiceDiscovery(discovery); } catch (Exception ignored) {}
        if (lock != null && lock.isHeld()) lock.release();
        super.onDestroy();
    }
}

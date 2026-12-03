package com.traversecalculator.app

import android.annotation.SuppressLint
import android.app.Activity
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.print.PrintAttributes
import android.print.PrintManager
import android.provider.OpenableColumns
import android.util.Base64
import android.webkit.JavascriptInterface
import android.webkit.WebChromeClient
import android.webkit.WebView
import android.webkit.WebViewClient
import org.json.JSONObject
import java.io.File

class MainActivity : Activity() {
    private lateinit var webView: WebView
    private lateinit var dataDirPath: String
    private var pendingSaveBytes: ByteArray? = null

    companion object {
        private const val REQ_PICK_FILE = 1001
        private const val REQ_SAVE_FILE = 1002
    }

    @SuppressLint("SetJavaScriptEnabled")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val dir = File(filesDir, "traverse_data")
        if (!dir.exists()) dir.mkdirs()
        dataDirPath = dir.absolutePath

        webView = WebView(this)
        setContentView(webView)

        webView.settings.apply {
            javaScriptEnabled = true
            domStorageEnabled = true
            allowFileAccess = true
            builtInZoomControls = false
            useWideViewPort = true
            loadWithOverviewMode = true
        }
        webView.webChromeClient = WebChromeClient()
        webView.webViewClient = WebViewClient()
        webView.addJavascriptInterface(JsBridge(), "AndroidBridge")
        webView.loadUrl("file:///android_asset/gui/index.html")
    }

    @Deprecated("Deprecated in Java")
    override fun onBackPressed() {
        if (this::webView.isInitialized && webView.canGoBack()) {
            webView.goBack()
        } else {
            super.onBackPressed()
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQ_PICK_FILE) {
            if (resultCode != RESULT_OK || data?.data == null) {
                deliverPickResult("null")
                return
            }
            val uri = data.data!!
            try {
                val bytes = contentResolver.openInputStream(uri)?.use { it.readBytes() } ?: ByteArray(0)
                val name = queryFileName(uri) ?: "imported_file"
                val b64 = Base64.encodeToString(bytes, Base64.NO_WRAP)
                val obj = JSONObject().apply {
                    put("name", name)
                    put("base64", b64)
                }
                deliverPickResult(JSONObject.quote(obj.toString()))
            } catch (_: Exception) {
                deliverPickResult("null")
            }
        } else if (requestCode == REQ_SAVE_FILE) {
            val bytes = pendingSaveBytes
            pendingSaveBytes = null
            if (resultCode != RESULT_OK || data?.data == null || bytes == null) {
                deliverSaveResult(false)
                return
            }
            try {
                contentResolver.openOutputStream(data.data!!)?.use { it.write(bytes) }
                deliverSaveResult(true)
            } catch (_: Exception) {
                deliverSaveResult(false)
            }
        }
    }

    private fun queryFileName(uri: Uri): String? {
        contentResolver.query(uri, null, null, null, null)?.use { c ->
            val idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
            if (idx >= 0 && c.moveToFirst()) return c.getString(idx)
        }
        return uri.lastPathSegment
    }

    private fun deliverPickResult(jsLiteral: String) {
        runOnUiThread {
            webView.evaluateJavascript("window.__androidFilePickResolver && window.__androidFilePickResolver($jsLiteral);", null)
        }
    }

    private fun deliverSaveResult(ok: Boolean) {
        runOnUiThread {
            webView.evaluateJavascript("window.__androidFileSaveResolver && window.__androidFileSaveResolver($ok);", null)
        }
    }

    inner class JsBridge {
        @JavascriptInterface
        fun nativeCall(reqJson: String): String {
            return BackendBridge.nativeCall(reqJson, dataDirPath)
        }

        @JavascriptInterface
        fun launchFilePicker(mime: String) {
            runOnUiThread {
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    type = if (mime.isNotEmpty()) mime else "*/*"
                }
                startActivityForResult(intent, REQ_PICK_FILE)
            }
        }

        @JavascriptInterface
        fun launchFileSaver(defaultName: String, mime: String, base64Data: String) {
            pendingSaveBytes = Base64.decode(base64Data, Base64.DEFAULT)
            runOnUiThread {
                val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    type = if (mime.isNotEmpty()) mime else "application/octet-stream"
                    putExtra(Intent.EXTRA_TITLE, defaultName)
                }
                startActivityForResult(intent, REQ_SAVE_FILE)
            }
        }

        @JavascriptInterface
        fun printWebView() {
            runOnUiThread {
                val pm = getSystemService(Context.PRINT_SERVICE) as PrintManager
                val adapter = webView.createPrintDocumentAdapter("Traverse_Form")
                pm.print("Traverse Computation Form", adapter, PrintAttributes.Builder().build())
            }
        }
    }
}

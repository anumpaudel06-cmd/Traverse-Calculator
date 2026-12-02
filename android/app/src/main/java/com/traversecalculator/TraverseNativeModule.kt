package com.traversecalculator

import android.app.Activity
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.os.CancellationSignal
import android.os.ParcelFileDescriptor
import android.print.PageRange
import android.print.PrintAttributes
import android.print.PrintDocumentAdapter
import android.print.PrintDocumentInfo
import android.print.PrintManager
import android.provider.OpenableColumns
import android.util.Base64
import com.facebook.react.bridge.ActivityEventListener
import com.facebook.react.bridge.Arguments
import com.facebook.react.bridge.BaseActivityEventListener
import com.facebook.react.bridge.Promise
import com.facebook.react.bridge.ReactApplicationContext
import com.facebook.react.bridge.ReactContextBaseJavaModule
import com.facebook.react.bridge.ReactMethod
import java.io.File
import java.io.FileOutputStream

class TraverseNativeModule(private val reactContext: ReactApplicationContext) :
    ReactContextBaseJavaModule(reactContext) {

    companion object {
        private const val REQ_PICK_FILE = 4101
        private const val REQ_SAVE_FILE = 4102
    }

    private var pickPromise: Promise? = null
    private var savePromise: Promise? = null
    private var pendingSaveBytes: ByteArray? = null

    private val activityListener: ActivityEventListener = object : BaseActivityEventListener() {
        override fun onActivityResult(activity: Activity, requestCode: Int, resultCode: Int, data: Intent?) {
            if (requestCode == REQ_PICK_FILE) {
                val p = pickPromise ?: return
                pickPromise = null
                if (resultCode != Activity.RESULT_OK || data?.data == null) {
                    p.reject("CANCELLED", "File selection cancelled")
                    return
                }
                try {
                    val uri = data.data!!
                    val name = queryFileName(uri) ?: "imported_file"
                    val bytes = reactContext.contentResolver.openInputStream(uri)?.use { it.readBytes() }
                        ?: throw IllegalStateException("Unable to read selected file")
                    val map = Arguments.createMap()
                    map.putString("name", name)
                    map.putString("base64", Base64.encodeToString(bytes, Base64.NO_WRAP))
                    p.resolve(map)
                } catch (e: Exception) {
                    p.reject("PICK_ERROR", e.message, e)
                }
            } else if (requestCode == REQ_SAVE_FILE) {
                val p = savePromise ?: return
                val bytes = pendingSaveBytes
                savePromise = null
                pendingSaveBytes = null
                if (resultCode != Activity.RESULT_OK || data?.data == null || bytes == null) {
                    p.reject("CANCELLED", "Save cancelled")
                    return
                }
                try {
                    val uri = data.data!!
                    reactContext.contentResolver.openOutputStream(uri)?.use { out ->
                        out.write(bytes)
                        out.flush()
                    } ?: throw IllegalStateException("Unable to open output stream")
                    p.resolve(queryFileName(uri) ?: uri.toString())
                } catch (e: Exception) {
                    p.reject("SAVE_ERROR", e.message, e)
                }
            }
        }
    }

    init {
        reactContext.addActivityEventListener(activityListener)
    }

    override fun getName(): String = "TraverseNative"

    private fun queryFileName(uri: Uri): String? {
        reactContext.contentResolver.query(uri, null, null, null, null)?.use { cursor ->
            val idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
            if (idx >= 0 && cursor.moveToFirst()) {
                return cursor.getString(idx)
            }
        }
        return uri.lastPathSegment
    }

    @ReactMethod
    fun saveState(key: String, value: String, promise: Promise) {
        try {
            val safe = key.replace(Regex("[^a-zA-Z0-9_-]"), "_")
            val file = File(reactContext.filesDir, "$safe.json")
            file.writeText(value, Charsets.UTF_8)
            promise.resolve(true)
        } catch (e: Exception) {
            promise.reject("STATE_WRITE_ERROR", e.message, e)
        }
    }

    @ReactMethod
    fun loadState(key: String, promise: Promise) {
        try {
            val safe = key.replace(Regex("[^a-zA-Z0-9_-]"), "_")
            val file = File(reactContext.filesDir, "$safe.json")
            if (file.exists()) {
                promise.resolve(file.readText(Charsets.UTF_8))
            } else {
                promise.resolve(null)
            }
        } catch (e: Exception) {
            promise.reject("STATE_READ_ERROR", e.message, e)
        }
    }

    @ReactMethod
    fun copyToClipboard(text: String, promise: Promise) {
        try {
            val cm = reactContext.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
            cm.setPrimaryClip(ClipData.newPlainText("Traverse Calculator", text))
            promise.resolve(true)
        } catch (e: Exception) {
            promise.reject("CLIPBOARD_ERROR", e.message, e)
        }
    }

    @ReactMethod
    fun pickFileBase64(promise: Promise) {
        val activity = reactContext.currentActivity
        if (activity == null) {
            promise.reject("NO_ACTIVITY", "No active Android activity")
            return
        }
        if (pickPromise != null) {
            promise.reject("BUSY", "File picker already open")
            return
        }
        pickPromise = promise
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
        }
        activity.startActivityForResult(intent, REQ_PICK_FILE)
    }

    @ReactMethod
    fun saveFileBase64(fileName: String, mimeType: String, base64Data: String, promise: Promise) {
        val activity = reactContext.currentActivity
        if (activity == null) {
            promise.reject("NO_ACTIVITY", "No active Android activity")
            return
        }
        if (savePromise != null) {
            promise.reject("BUSY", "Save dialog already open")
            return
        }
        try {
            pendingSaveBytes = Base64.decode(base64Data, Base64.DEFAULT)
            savePromise = promise
            val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
                addCategory(Intent.CATEGORY_OPENABLE)
                type = mimeType
                putExtra(Intent.EXTRA_TITLE, fileName)
            }
            activity.startActivityForResult(intent, REQ_SAVE_FILE)
        } catch (e: Exception) {
            savePromise = null
            pendingSaveBytes = null
            promise.reject("SAVE_ERROR", e.message, e)
        }
    }

    @ReactMethod
    fun printPdfBase64(jobName: String, base64Data: String, promise: Promise) {
        val activity = reactContext.currentActivity
        if (activity == null) {
            promise.reject("NO_ACTIVITY", "No active Android activity")
            return
        }
        try {
            val bytes = Base64.decode(base64Data, Base64.DEFAULT)
            activity.runOnUiThread {
                val printManager = activity.getSystemService(Context.PRINT_SERVICE) as PrintManager
                val adapter = object : PrintDocumentAdapter() {
                    override fun onLayout(
                        oldAttributes: PrintAttributes?,
                        newAttributes: PrintAttributes,
                        cancellationSignal: CancellationSignal?,
                        callback: LayoutResultCallback,
                        extras: Bundle?
                    ) {
                        if (cancellationSignal?.isCanceled == true) {
                            callback.onLayoutCancelled()
                            return
                        }
                        val info = PrintDocumentInfo.Builder("$jobName.pdf")
                            .setContentType(PrintDocumentInfo.CONTENT_TYPE_DOCUMENT)
                            .setPageCount(PrintDocumentInfo.PAGE_COUNT_UNKNOWN)
                            .build()
                        callback.onLayoutFinished(info, true)
                    }

                    override fun onWrite(
                        pages: Array<out PageRange>?,
                        destination: ParcelFileDescriptor,
                        cancellationSignal: CancellationSignal?,
                        callback: WriteResultCallback
                    ) {
                        try {
                            FileOutputStream(destination.fileDescriptor).use { out ->
                                out.write(bytes)
                                out.flush()
                            }
                            callback.onWriteFinished(arrayOf(PageRange.ALL_PAGES))
                        } catch (e: Exception) {
                            callback.onWriteFailed(e.message)
                        }
                    }
                }
                printManager.print(jobName, adapter, null)
            }
            promise.resolve("Opened Android Print dialog")
        } catch (e: Exception) {
            promise.reject("PRINT_ERROR", e.message, e)
        }
    }
}

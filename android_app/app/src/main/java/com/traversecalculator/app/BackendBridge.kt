package com.traversecalculator.app

object BackendBridge {
    init {
        System.loadLibrary("traverse_backend")
    }

    @JvmStatic
    external fun nativeCall(reqJson: String, dataDir: String): String
}

package com.jojo.psx

object NativeCore {
    init {
        System.loadLibrary("psxcore")
    }

    external fun nativeInitCore(): Boolean
    external fun nativeIsBiosReady(): Boolean
    external fun nativeLoadGame(romPath: String): Boolean
}

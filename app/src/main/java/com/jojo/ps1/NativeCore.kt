package com.jojo.psx

object NativeCore {
    init {
        System.loadLibrary("psxcore")
    }

    const val PAD_SELECT   = 1 shl 0
    const val PAD_L3       = 1 shl 1
    const val PAD_R3       = 1 shl 2
    const val PAD_START    = 1 shl 3
    const val PAD_UP       = 1 shl 4
    const val PAD_RIGHT    = 1 shl 5
    const val PAD_DOWN     = 1 shl 6
    const val PAD_LEFT     = 1 shl 7
    const val PAD_L2       = 1 shl 8
    const val PAD_R2       = 1 shl 9
    const val PAD_L1       = 1 shl 10
    const val PAD_R1       = 1 shl 11
    const val PAD_TRIANGLE = 1 shl 12
    const val PAD_CIRCLE   = 1 shl 13
    const val PAD_CROSS    = 1 shl 14
    const val PAD_SQUARE   = 1 shl 15

    external fun nativeGetLastError(): String
    external fun nativeInitCore(systemDir: String, saveDir: String): Boolean
    external fun nativeLoadGame(romPath: String): Boolean
    external fun nativeResetGame()
    external fun nativeApplySettings(
        widescreenStretch: Boolean,
        bilinearFilter: Boolean,
        audioEnabled: Boolean,
        audioVolume: Float,
        analogMode: Int,
        frameSkip: Int
    )
    external fun nativeSetInputState(padMask: Int, analogX: Int, analogY: Int)
    external fun nativeOnSurfaceCreated()
    external fun nativeOnSurfaceChanged(width: Int, height: Int)
    external fun nativeOnDrawFrame(isPaused: Boolean)
    external fun nativeStopGame()
}

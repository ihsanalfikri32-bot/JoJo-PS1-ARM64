package com.jojo.psx

object NativeCore {

    const val BTN_CROSS    = 1 shl 0
    const val BTN_SQUARE   = 1 shl 1
    const val BTN_SELECT   = 1 shl 2
    const val BTN_START    = 1 shl 3
    const val BTN_UP       = 1 shl 4
    const val BTN_DOWN     = 1 shl 5
    const val BTN_LEFT     = 1 shl 6
    const val BTN_RIGHT    = 1 shl 7
    const val BTN_CIRCLE   = 1 shl 8
    const val BTN_TRIANGLE = 1 shl 9
    const val BTN_L1       = 1 shl 10
    const val BTN_R1       = 1 shl 11
    const val BTN_L2       = 1 shl 12
    const val BTN_R2       = 1 shl 13

    init {
        val candidates = listOf("native-lib", "jojo_psx", "jojo_ps1")
        for (lib in candidates) {
            try {
                System.loadLibrary(lib)
                break
            } catch (_: UnsatisfiedLinkError) {
            }
        }
    }

    external fun nativeInitCore(sysDir: String, saveDir: String): Boolean
    external fun nativeUpdateSaveDir(saveDir: String)
    external fun nativeGetLastError(): String
    external fun nativeLoadGame(romPath: String): Boolean
    external fun nativeRunFrame()
    external fun nativeSaveMemoryCard()
    external fun nativeSetInputState(buttonMask: Int, lx: Int, ly: Int, rx: Int, ry: Int)

    external fun nativeApplyConfig(
        bilinear: Int,
        frameskip: Int,
        soundEnabled: Int,
        dithering: Int,
        enhancedRes: Int,
        analogMode: Int,
        vsCpuBot: Int
    )

    external fun nativeSetCheats(
        infHp: Boolean,
        infStand: Boolean,
        maxSuper: Boolean,
        infTime: Boolean,
        unlockAll: Boolean
    )

    external fun nativeGetVideoWidth(): Int
    external fun nativeGetVideoHeight(): Int
    external fun nativeCopyVideoFrame(outPixels: IntArray): Int
    external fun nativeReadAudioSamples(outSamples: ShortArray): Int
    external fun nativeResetGame()
    external fun nativeShutdown()
}

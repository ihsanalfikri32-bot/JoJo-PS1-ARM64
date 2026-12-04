package com.jojo.psx

object NativeCore {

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
    external fun nativeGetLastError(): String
    external fun nativeLoadGame(romPath: String): Boolean
    external fun nativeRunFrame()
    external fun nativeSaveMemoryCard()
    external fun nativeSetInputState(buttonMask: Int, analogX: Int, analogY: Int)

    external fun nativeSetOptions(
        bilinear: Boolean,
        frameskip: Int,
        soundEnabled: Boolean,
        dithering: Boolean,
        enhancedRes: Boolean,
        analogMode: Boolean,
        cheatInfHp: Boolean,
        cheatInfStand: Boolean,
        cheatMaxSuper: Boolean,
        cheatInfTime: Boolean,
        cheatUnlockAll: Boolean
    )

    external fun nativeGetVideoWidth(): Int
    external fun nativeGetVideoHeight(): Int
    external fun nativeCopyVideoFrame(outPixels: IntArray): Int
    external fun nativeReadAudioSamples(outSamples: ShortArray): Int
    external fun nativeResetGame()
    external fun nativeShutdown()
}

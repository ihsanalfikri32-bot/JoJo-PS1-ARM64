package com.jojo.psx

object NativeCore {
    init {
        System.loadLibrary("native-lib")
    }

    const val DEVICE_JOYPAD_DIGITAL = 1
    const val DEVICE_DUALSHOCK_ANALOG = 5

    const val BTN_CROSS = 1 shl 0
    const val BTN_SQUARE = 1 shl 1
    const val BTN_SELECT = 1 shl 2
    const val BTN_START = 1 shl 3
    const val BTN_UP = 1 shl 4
    const val BTN_DOWN = 1 shl 5
    const val BTN_LEFT = 1 shl 6
    const val BTN_RIGHT = 1 shl 7
    const val BTN_CIRCLE = 1 shl 8
    const val BTN_TRIANGLE = 1 shl 9
    const val BTN_L1 = 1 shl 10
    const val BTN_R1 = 1 shl 11
    const val BTN_L2 = 1 shl 12
    const val BTN_R2 = 1 shl 13
    const val BTN_L3 = 1 shl 14
    const val BTN_R3 = 1 shl 15

    @JvmStatic
    external fun nativeInitCore(systemDir: String, saveDir: String): Boolean

    @JvmStatic
    external fun nativeLoadGame(romPath: String): Boolean

    @JvmStatic
    external fun nativeRunFrame()

    @JvmStatic
    external fun nativeRenderGl(viewWidth: Int, viewHeight: Int)

    @JvmStatic
    external fun nativeSetInputState(mask: Int, lx: Int, ly: Int, rx: Int, ry: Int)

    @JvmStatic
    external fun nativeSetControllerMode(deviceType: Int)

    @JvmStatic
    external fun nativeResetGame()

    @JvmStatic
    external fun nativeSaveState(slot: Int): Boolean

    @JvmStatic
    external fun nativeLoadState(slot: Int): Boolean

    @JvmStatic
    external fun nativeApplyConfig(
        bilinear: Int,
        frameskip: Int,
        soundEnabled: Int,
        dithering: Int,
        enhancedRes: Int,
        analogMode: Int
    )

    @JvmStatic
    external fun nativeSetCheats(
        infHp: Boolean,
        infStand: Boolean,
        maxSuper: Boolean,
        infTime: Boolean,
        unlockAll: Boolean
    )

    @JvmStatic
    external fun nativeFlushMemoryCard()

    @JvmStatic
    external fun nativeGetLastError(): String

    @JvmStatic
    external fun nativeDestroyCore()
}

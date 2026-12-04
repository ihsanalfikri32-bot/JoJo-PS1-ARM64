package com.jojo.psx

object NativeCore {
    init {
        System.loadLibrary("native-lib")
    }

    const val DEVICE_JOYPAD_DIGITAL = 1
    const val DEVICE_DUALSHOCK_ANALOG = 5

    // Bitmask sesuai urutan Libretro RETRO_DEVICE_ID_JOYPAD_*
    const val BTN_CROSS = 1 shl 0      // RETRO_DEVICE_ID_JOYPAD_B
    const val BTN_SQUARE = 1 shl 1     // RETRO_DEVICE_ID_JOYPAD_Y
    const val BTN_SELECT = 1 shl 2     // RETRO_DEVICE_ID_JOYPAD_SELECT
    const val BTN_START = 1 shl 3      // RETRO_DEVICE_ID_JOYPAD_START
    const val BTN_UP = 1 shl 4         // RETRO_DEVICE_ID_JOYPAD_UP
    const val BTN_DOWN = 1 shl 5       // RETRO_DEVICE_ID_JOYPAD_DOWN
    const val BTN_LEFT = 1 shl 6       // RETRO_DEVICE_ID_JOYPAD_LEFT
    const val BTN_RIGHT = 1 shl 7      // RETRO_DEVICE_ID_JOYPAD_RIGHT
    const val BTN_CIRCLE = 1 shl 8     // RETRO_DEVICE_ID_JOYPAD_A
    const val BTN_TRIANGLE = 1 shl 9   // RETRO_DEVICE_ID_JOYPAD_X
    const val BTN_L1 = 1 shl 10        // RETRO_DEVICE_ID_JOYPAD_L
    const val BTN_R1 = 1 shl 11        // RETRO_DEVICE_ID_JOYPAD_R
    const val BTN_L2 = 1 shl 12        // RETRO_DEVICE_ID_JOYPAD_L2
    const val BTN_R2 = 1 shl 13        // RETRO_DEVICE_ID_JOYPAD_R2
    const val BTN_L3 = 1 shl 14        // RETRO_DEVICE_ID_JOYPAD_L3
    const val BTN_R3 = 1 shl 15        // RETRO_DEVICE_ID_JOYPAD_R3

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
    external fun nativeGetLastError(): String

    @JvmStatic
    external fun nativeDestroyCore()
}

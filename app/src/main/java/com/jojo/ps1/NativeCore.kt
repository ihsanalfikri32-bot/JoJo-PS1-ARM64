package com.jojo.psx

object NativeCore {
    init {
        // Harus sama dengan nama library di CMakeLists.txt: add_library(psxcore SHARED ...)
        System.loadLibrary("psxcore")
    }

    /**
     * Menginisialisasi core PS1 dengan BIOS SCPH1001 yang sudah tertanam di dalam .so.
     * Tidak membutuhkan file BIOS eksternal dari user.
     */
    external fun nativeInitCore(): Boolean

    /**
     * Mengecek kesiapan BIOS tertanam.
     */
    external fun nativeIsBiosReady(): Boolean

    /**
     * Memuat file ROM game PS1 (.chd, .bin, .iso, .img, .pbp) dan langsung memulai permainan.
     */
    external fun nativeLoadGame(romPath: String): Boolean
}

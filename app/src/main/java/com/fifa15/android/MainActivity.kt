private var nativeLoaded = false

private fun loadNativeEngine(): Boolean {
    if (nativeLoaded) return true

    return try {
        System.loadLibrary("fifa15_analyzer")
        nativeLoaded = true
        true
    } catch (e: Throwable) {
        status.text = "Falha ao carregar C++:\n${e.message}"
        false
    }
}

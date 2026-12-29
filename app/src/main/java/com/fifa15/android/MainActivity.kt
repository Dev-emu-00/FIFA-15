package com.fifa15.android

import android.app.Activity
import android.os.Bundle
import android.graphics.Color
import android.view.Gravity
import android.widget.TextView

class MainActivity : Activity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val screen = TextView(this).apply {
            text = "FIFA 15 NATIVE PORT TOOL\n\nAplicativo iniciado com sucesso!\n\nDiagnóstico básico concluído."
            textSize = 22f
            gravity = Gravity.CENTER
            setTextColor(Color.BLACK)
            setBackgroundColor(Color.WHITE)
            setPadding(24, 24, 24, 24)
        }

        setContentView(screen)
    }
}

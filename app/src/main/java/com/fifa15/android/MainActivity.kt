package com.fifa15.android

import android.app.Activity
import android.os.Bundle
import android.content.Intent
import android.net.Uri
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast

class MainActivity : Activity() {

    private lateinit var status: TextView
    private var nativeLoaded = false

    companion object {
        private const val PICK_FOLDER = 1001
    }

    private external fun analyzeHeader(input: ByteArray): String

    private fun loadNativeEngine(): Boolean {
        if (nativeLoaded) return true

        return try {
            System.loadLibrary("fifa15_analyzer")
            nativeLoaded = true
            true
        } catch (e: Throwable) {
            status.text = "Falha ao carregar motor C++:\n${e.javaClass.simpleName}\n${e.message}"
            false
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val layout = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(32, 48, 32, 32)
        }

        val title = TextView(this).apply {
            text = "FIFA 15 - Analisador"
            textSize = 25f
        }

        status = TextView(this).apply {
            text = "Aplicativo iniciado.\nMotor C++ aguardando teste."
            textSize = 16f
            setPadding(0, 32, 0, 32)
        }

        val selectButton = Button(this).apply {
            text = "SELECIONAR PASTA DO JOGO"

            setOnClickListener {
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                startActivityForResult(intent, PICK_FOLDER)
            }
        }

        val testButton = Button(this).apply {
            text = "TESTAR MOTOR C++"

            setOnClickListener {
                try {
                    if (!loadNativeEngine()) return@setOnClickListener

                    val sample = byteArrayOf(
                        0x58, 0x45, 0x58, 0x32
                    )

                    status.text = analyzeHeader(sample)

                } catch (e: Throwable) {
                    status.text =
                        "Erro no teste:\n${e.javaClass.simpleName}\n${e.message}"
                }
            }
        }

        layout.addView(title)
        layout.addView(status)
        layout.addView(selectButton)
        layout.addView(testButton)

        setContentView(layout)
    }

    @Deprecated("Compatibilidade com seleção de pastas")
    override fun onActivityResult(
        requestCode: Int,
        resultCode: Int,
        data: Intent?
    ) {
        super.onActivityResult(requestCode, resultCode, data)

        if (requestCode == PICK_FOLDER &&
            resultCode == RESULT_OK
        ) {
            val uri: Uri = data?.data ?: return

            val flags = data.flags and
                (Intent.FLAG_GRANT_READ_URI_PERMISSION or
                 Intent.FLAG_GRANT_WRITE_URI_PERMISSION)

            try {
                contentResolver.takePersistableUriPermission(
                    uri,
                    flags
                )
            } catch (_: Exception) {
            }

            status.text = "Pasta selecionada:\n$uri"

            Toast.makeText(
                this,
                "Pasta selecionada!",
                Toast.LENGTH_SHORT
            ).show()
        }
    }
}

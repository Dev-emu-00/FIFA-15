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

    companion object {
        private const val PICK_FOLDER = 1001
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
            text = "Selecione a pasta do FIFA 15 para começar."
            textSize = 16f
            setPadding(0, 32, 0, 32)
        }

        val button = Button(this).apply {
            text = "SELECIONAR PASTA DO JOGO"
            setOnClickListener {
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                startActivityForResult(intent, PICK_FOLDER)
            }
        }

        layout.addView(title)
        layout.addView(status)
        layout.addView(button)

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

            contentResolver.takePersistableUriPermission(
                uri,
                flags
            )

            status.text = "Pasta selecionada!\n\n$uri"

            Toast.makeText(
                this,
                "Pasta do FIFA 15 selecionada!",
                Toast.LENGTH_SHORT
            ).show()
        }
    }
}

package com.fifa15.android

import android.app.Activity
import android.os.Bundle
import android.content.Intent
import android.content.Context
import android.net.Uri
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.provider.DocumentsContract
import android.view.Gravity
import android.view.ViewGroup
import android.widget.*

class MainActivity : Activity() {

    private val prefs by lazy {
        getSharedPreferences("FIFA15", Context.MODE_PRIVATE)
    }

    private var gameFolder: Uri? = null
    private var gameFilesFound = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        try {
            val saved = prefs.getString("game_folder", null)

            if (saved != null) {
                gameFolder = Uri.parse(saved)

                try {
                    checkGameFiles()
                    showMainScreen()
                } catch (e: Throwable) {
                    showError(e)
                }
            } else {
                showFolderScreen()
            }

        } catch (e: Throwable) {
            showError(e)
        }
    }

    private fun showError(e: Throwable) {
        val message = """
            ERRO AO INICIAR FIFA 15

            Tipo: ${e.javaClass.name}

            Mensagem:
            ${e.message ?: "Sem descrição"}

        """.trimIndent()

        val screen = TextView(this).apply {
            text = message
            textSize = 16f
            gravity = Gravity.CENTER
            setTextColor(Color.WHITE)
            setPadding(24, 24, 24, 24)
            setBackgroundColor(Color.rgb(100, 15, 15))
        }

        setContentView(screen)
    }

    private fun makeBackground(
        color: Int,
        radius: Float = 16f
    ): GradientDrawable {
        return GradientDrawable().apply {
            setColor(color)
            cornerRadius = radius
            setStroke(2, Color.rgb(90, 100, 110))
        }
    }

    private fun makeButton(
        label: String,
        color: Int,
        action: () -> Unit
    ): Button {
        return Button(this).apply {
            text = label
            textSize = 16f
            setTextColor(Color.WHITE)
            isAllCaps = false
            background = makeBackground(color)
            setPadding(12, 16, 12, 16)

            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                setMargins(6, 7, 6, 7)
            }

            setOnClickListener {
                try {
                    action()
                } catch (e: Throwable) {
                    showError(e)
                }
            }
        }
    }

    private fun showFolderScreen() {
        val layout = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(24, 30, 24, 30)
            setBackgroundColor(Color.rgb(12, 20, 31))
        }

        val title = TextView(this).apply {
            text = "EA SPORTS\nFIFA 15"
            textSize = 34f
            gravity = Gravity.CENTER
            setTextColor(Color.WHITE)
            setTypeface(null, Typeface.BOLD)
        }

        val description = TextView(this).apply {
            text = "\nFIFA 15 NATIVE PORT TOOL\n\n" +
                    "Selecione a pasta que contém os arquivos " +
                    "originais do FIFA 15 de Xbox 360."
            textSize = 17f
            gravity = Gravity.CENTER
            setTextColor(Color.LTGRAY)
        }

        layout.addView(title)
        layout.addView(description)

        layout.addView(
            makeButton(
                "📁 SELECIONAR PASTA DO JOGO",
                Color.rgb(160, 35, 30)
            ) {
                selectGameFolder()
            }
        )

        setContentView(layout)
    }

    private fun selectGameFolder() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).apply {
            addFlags(
                Intent.FLAG_GRANT_READ_URI_PERMISSION or
                Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
                Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
            )
        }

        startActivityForResult(intent, 100)
    }

    @Deprecated("Compatibilidade com seletor de pastas")
    override fun onActivityResult(
        requestCode: Int,
        resultCode: Int,
        data: Intent?
    ) {
        super.onActivityResult(requestCode, resultCode, data)

        if (requestCode == 100 && resultCode == RESULT_OK) {
            val uri = data?.data ?: return

            try {
                val flags = data.flags and (
                    Intent.FLAG_GRANT_READ_URI_PERMISSION or
                    Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                )

                contentResolver.takePersistableUriPermission(
                    uri,
                    flags
                )

                gameFolder = uri

                prefs.edit()
                    .putString("game_folder", uri.toString())
                    .apply()

                checkGameFiles()
                showMainScreen()

            } catch (e: Throwable) {
                showError(e)
            }
        }

        if (requestCode == 101 && resultCode == RESULT_OK) {
            val fileUri = data?.data ?: return

            showMessage(
                "Arquivo selecionado",
                "URI do arquivo:\n$fileUri"
            )
        }
    }

    private fun checkGameFiles() {
        val uri = gameFolder ?: return

        val documentId =
            DocumentsContract.getTreeDocumentId(uri)

        val childrenUri =
            DocumentsContract.buildChildDocumentsUriUsingTree(
                uri,
                documentId
            )

        val found = mutableSetOf<String>()

        contentResolver.query(
            childrenUri,
            arrayOf(
                DocumentsContract.Document.COLUMN_DISPLAY_NAME
            ),
            null,
            null,
            null
        )?.use { cursor ->

            val index = cursor.getColumnIndex(
                DocumentsContract.Document.COLUMN_DISPLAY_NAME
            )

            while (cursor.moveToNext()) {
                if (index >= 0) {
                    found.add(cursor.getString(index))
                }
            }
        }

        gameFilesFound =
            found.any { it.equals("default.xex", true) } &&
            found.any { it.equals("data", true) }
    }

    private fun showMainScreen() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(12, 12, 12, 12)
            setBackgroundColor(Color.rgb(12, 20, 31))
        }

        val scroll = ScrollView(this)

        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
        }

        val header = TextView(this).apply {
            text = "EA SPORTS  |  FIFA 15"
            textSize = 27f
            gravity = Gravity.CENTER
            setTextColor(Color.WHITE)
            setTypeface(null, Typeface.BOLD)
            setPadding(8, 20, 8, 20)
        }

        content.addView(header)

        val hero = TextView(this).apply {
            text = "\n\nFIFA 15\n\nULTIMATE TEAM\n\n" +
                    "O futebol mais real\nno Android\n\n"
            textSize = 27f
            gravity = Gravity.CENTER
            setTextColor(Color.WHITE)
            setTypeface(null, Typeface.BOLD)
            background = makeBackground(
                Color.rgb(28, 48, 68),
                20f
            )
            setPadding(12, 35, 12, 35)
        }

        content.addView(hero)

        content.addView(
            makeButton(
                "⚽ JOGAR AGORA",
                Color.rgb(160, 35, 30)
            ) {
                checkGameFiles()

                val message = if (gameFilesFound) {
                    "Arquivos principais encontrados.\n\n" +
                    "O runtime Xbox 360 ainda precisa ser integrado."
                } else {
                    "Não foi possível confirmar os arquivos principais."
                }

                showMessage("FIFA 15", message)
            }
        )

        content.addView(
            makeButton(
                "🧩 PATCHES",
                Color.rgb(35, 48, 57)
            ) {
                showMessage(
                    "Patches",
                    "Gerenciador de patches em desenvolvimento."
                )
            }
        )

        content.addView(
            makeButton(
                "⚙️ CONFIGURAÇÕES",
                Color.rgb(35, 48, 57)
            ) {
                showMessage(
                    "Configurações",
                    "Configurações gráficas e de áudio em desenvolvimento."
                )
            }
        )

        content.addView(
            makeButton(
                "📁 ADICIONAR ARQUIVO",
                Color.rgb(35, 48, 57)
            ) {
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
                    type = "*/*"
                    addCategory(Intent.CATEGORY_OPENABLE)
                }

                startActivityForResult(intent, 101)
            }
        )

        content.addView(
            makeButton(
                "🚪 SAIR",
                Color.rgb(35, 48, 57)
            ) {
                finish()
            }
        )

        val status = TextView(this).apply {
            text = if (gameFilesFound) {
                "✓ PASTA SELECIONADA\nArquivos principais encontrados"
            } else {
                "⚠ PASTA SELECIONADA\nVerificação incompleta"
            }

            textSize = 14f
            setTextColor(Color.WHITE)
            gravity = Gravity.CENTER
            setPadding(8, 20, 8, 20)
        }

        content.addView(status)

        content.addView(
            makeButton(
                "TROCAR PASTA DO JOGO",
                Color.rgb(45, 65, 80)
            ) {
                selectGameFolder()
            }
        )

        scroll.addView(content)

        root.addView(
            scroll,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                0,
                1f
            )
        )

        setContentView(root)
    }

    private fun showMessage(
        title: String,
        message: String
    ) {
        android.app.AlertDialog.Builder(this)
            .setTitle(title)
            .setMessage(message)
            .setPositiveButton("OK", null)
            .show()
    }
}

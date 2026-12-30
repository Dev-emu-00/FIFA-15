package com.fifa15.android

import android.app.Activity
import android.os.Bundle
import android.content.Intent
import android.content.Context
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.provider.DocumentsContract
import android.widget.*
import android.view.Gravity
import android.view.ViewGroup

class MainActivity : Activity() {

    private val prefs by lazy {
        getSharedPreferences("FIFA15", Context.MODE_PRIVATE)
    }

    private var gameFolder: android.net.Uri? = null
    private var gameFilesFound = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val saved = prefs.getString("game_folder", null)

        if (saved != null) {
            try {
                gameFolder = android.net.Uri.parse(saved)
                checkGameFiles()
                showMainScreen()
            } catch (e: Exception) {
                showFolderScreen()
            }
        } else {
            showFolderScreen()
        }
    }

    private fun background(color: Int, radius: Float = 16f): GradientDrawable {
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
            textSize = 17f
            setTextColor(Color.WHITE)
            isAllCaps = false
            background = background(color)
            setPadding(12, 18, 12, 18)
            setOnClickListener { action() }

            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                setMargins(8, 8, 8, 8)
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
            text = "\nFIFA 15 NATIVE PORT TOOL\n\n"
            text += "Selecione a pasta onde estão os arquivos "
            text += "originais do FIFA 15 de Xbox 360."
            textSize = 17f
            gravity = Gravity.CENTER
            setTextColor(Color.LTGRAY)
        }

        layout.addView(title)
        layout.addView(description)

        layout.addView(
            makeButton(
                "📁  SELECIONAR PASTA DO JOGO",
                Color.rgb(160, 35, 30)
            ) {
                selectGameFolder()
            }
        )

        setContentView(layout)
    }

    private fun selectGameFolder() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
        intent.addFlags(
            Intent.FLAG_GRANT_READ_URI_PERMISSION or
            Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
            Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
        )
        startActivityForResult(intent, 100)
    }

    @Deprecated("Using compatible folder picker result")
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

                contentResolver.takePersistableUriPermission(uri, flags)

                gameFolder = uri
                prefs.edit()
                    .putString("game_folder", uri.toString())
                    .apply()

                checkGameFiles()
                showMainScreen()

            } catch (e: Exception) {
                Toast.makeText(
                    this,
                    "Não foi possível acessar essa pasta.",
                    Toast.LENGTH_LONG
                ).show()
            }
        }
    }

    private fun checkGameFiles() {
        val uri = gameFolder ?: return

        try {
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
                arrayOf(DocumentsContract.Document.COLUMN_DISPLAY_NAME),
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

        } catch (e: Exception) {
            gameFilesFound = false
        }
    }

    private fun showMainScreen() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.rgb(12, 20, 31))
            setPadding(12, 12, 12, 12)
        }

        val scroll = ScrollView(this)
        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
        }

        val header = TextView(this).apply {
            text = "EA SPORTS     FIFA 15"
            textSize = 27f
            setTextColor(Color.WHITE)
            setTypeface(null, Typeface.BOLD)
            gravity = Gravity.CENTER
            setPadding(8, 18, 8, 18)
        }

        content.addView(header)

        val hero = TextView(this).apply {
            text = "\n\nFIFA 15\n\nULTIMATE TEAM\n\n"
            text += "O futebol mais real,\nagora no Android!\n\n"
            textSize = 27f
            gravity = Gravity.CENTER
            setTextColor(Color.WHITE)
            setTypeface(null, Typeface.BOLD)
            background = background(Color.rgb(28, 48, 68), 20f)
            setPadding(12, 35, 12, 35)
        }

        content.addView(hero)

        content.addView(
            makeButton("⚽  JOGAR AGORA", Color.rgb(160, 35, 30)) {
                checkGameFiles()

                val message = if (gameFilesFound) {
                    "Arquivos principais encontrados. " +
                    "O runtime Xbox 360 ainda precisa ser integrado."
                } else {
                    "Arquivos do jogo incompletos ou não encontrados."
                }

                alert("FIFA 15", message)
            }
        )

        content.addView(
            makeButton("🧩  PATCHES", Color.rgb(35, 48, 57)) {
                alert("Patches", "Gerenciador de patches em desenvolvimento.")
            }
        )

        content.addView(
            makeButton("⚙️  CONFIGURAÇÕES", Color.rgb(35, 48, 57)) {
                alert("Configurações", "Configurações gráficas e de áudio serão implementadas aqui.")
            }
        )

        content.addView(
            makeButton("📁  ADICIONAR ARQUIVO", Color.rgb(35, 48, 57)) {
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
                    type = "*/*"
                    addCategory(Intent.CATEGORY_OPENABLE)
                }
                startActivityForResult(intent, 101)
            }
        )

        content.addView(
            makeButton("🚪  SAIR", Color.rgb(35, 48, 57)) {
                finish()
            }
        )

        val folderStatus = TextView(this).apply {
            val folderName = gameFolder?.lastPathSegment ?: "Pasta selecionada"

            text = if (gameFilesFound) {
                "✓ Pasta selecionada\n$folderName\nArquivos principais encontrados"
            } else {
                "⚠ Pasta selecionada\n$folderName\nVerificação incompleta"
            }

            textSize = 14f
            setTextColor(Color.WHITE)
            gravity = Gravity.CENTER
            setPadding(8, 20, 8, 20)
        }

        content.addView(folderStatus)

        content.addView(
            makeButton("TROCAR PASTA DO JOGO", Color.rgb(45, 65, 80)) {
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

    private fun alert(title: String, message: String) {
        android.app.AlertDialog.Builder(this)
            .setTitle(title)
            .setMessage(message)
            .setPositiveButton("OK", null)
            .show()
    }
}

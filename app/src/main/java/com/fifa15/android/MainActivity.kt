package com.fifa15.android

import android.app.Activity
import android.app.AlertDialog
import android.os.Bundle
import android.content.Intent
import android.content.Context
import android.net.Uri
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.LinearGradient
import android.graphics.Shader
import android.graphics.drawable.GradientDrawable
import android.provider.DocumentsContract
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.*

class MainActivity : Activity() {

    private val prefs by lazy {
        getSharedPreferences("FIFA15", Context.MODE_PRIVATE)
    }

    private var gameFolder: Uri? = null
    private var gameFilesFound = false

    private val gold = Color.rgb(224, 185, 91)
    private val red = Color.rgb(157, 28, 28)
    private val dark = Color.rgb(12, 20, 29)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        window.statusBarColor = Color.rgb(7, 13, 23)
        window.navigationBarColor = Color.rgb(7, 13, 23)

        val saved = prefs.getString("game_folder", null)

        if (saved != null) {
            gameFolder = Uri.parse(saved)

            try {
                checkGameFiles()
            } catch (_: Exception) {
                gameFilesFound = false
            }
        }

        showMainScreen()
    }

    private fun dp(value: Int): Int {
        return (value * resources.displayMetrics.density).toInt()
    }

    private fun panel(
        color: Int = Color.rgb(24, 34, 43),
        radius: Int = 16,
        stroke: Int = gold
    ): GradientDrawable {

        return GradientDrawable().apply {
            setColor(color)
            cornerRadius = dp(radius).toFloat()
            setStroke(dp(1), stroke)
        }
    }

    private fun makeText(
        value: String,
        size: Float,
        color: Int = Color.WHITE,
        bold: Boolean = false
    ): TextView {

        return TextView(this).apply {
            text = value
            textSize = size
            setTextColor(color)
            gravity = Gravity.CENTER

            if (bold) {
                setTypeface(null, Typeface.BOLD)
            }
        }
    }

    // FUNDO DE ESTÁDIO

    private class StadiumBackground(context: Context) : View(context) {

        private val paint = Paint(Paint.ANTI_ALIAS_FLAG)

        // Correção: dp também existe dentro desta classe.
        private fun dp(value: Int): Int {
            return (value * resources.displayMetrics.density).toInt()
        }

        override fun onDraw(canvas: Canvas) {
            super.onDraw(canvas)

            val w = width.toFloat()
            val h = height.toFloat()

            paint.shader = LinearGradient(
                0f,
                0f,
                0f,
                h,
                intArrayOf(
                    Color.rgb(7, 17, 35),
                    Color.rgb(23, 36, 48),
                    Color.rgb(12, 28, 25),
                    Color.rgb(5, 13, 20)
                ),
                null,
                Shader.TileMode.CLAMP
            )

            canvas.drawRect(0f, 0f, w, h, paint)
            paint.shader = null

            // Iluminação do estádio.

            paint.color = Color.WHITE
            paint.alpha = 220

            val positions = listOf(
                0.04f to 0.08f,
                0.14f to 0.12f,
                0.28f to 0.05f,
                0.72f to 0.05f,
                0.86f to 0.12f,
                0.96f to 0.08f
            )

            for ((x, y) in positions) {

                canvas.drawCircle(
                    w * x,
                    h * y,
                    dp(3).toFloat(),
                    paint
                )

                val glow = Paint(Paint.ANTI_ALIAS_FLAG).apply {
                    color = Color.WHITE
                    alpha = 35
                }

                canvas.drawCircle(
                    w * x,
                    h * y,
                    dp(10).toFloat(),
                    glow
                )
            }

            // Arquibancadas.

            paint.color = Color.rgb(40, 49, 58)
            paint.alpha = 180

            canvas.drawRect(
                0f,
                h * 0.20f,
                w,
                h * 0.48f,
                paint
            )

            for (i in 0..8) {

                paint.color = if (i % 2 == 0) {
                    Color.rgb(75, 85, 93)
                } else {
                    Color.rgb(25, 36, 44)
                }

                paint.alpha = 110

                canvas.drawRect(
                    0f,
                    h * (0.22f + i * 0.028f),
                    w,
                    h * (0.235f + i * 0.028f),
                    paint
                )
            }

            // Gramado.

            paint.shader = LinearGradient(
                0f,
                h * 0.55f,
                0f,
                h,
                Color.rgb(31, 82, 48),
                Color.rgb(7, 30, 22),
                Shader.TileMode.CLAMP
            )

            canvas.drawRect(
                0f,
                h * 0.55f,
                w,
                h,
                paint
            )

            paint.shader = null

            // Marcações do campo.

            paint.color = Color.WHITE
            paint.alpha = 65
            paint.style = Paint.Style.STROKE
            paint.strokeWidth = dp(2).toFloat()

            canvas.drawRect(
                w * 0.08f,
                h * 0.68f,
                w * 0.92f,
                h * 0.98f,
                paint
            )

            canvas.drawCircle(
                w / 2f,
                h * 0.83f,
                w * 0.13f,
                paint
            )

            paint.style = Paint.Style.FILL
            paint.alpha = 255
        }
    }

    private fun createBackground(): FrameLayout {

        return FrameLayout(this).apply {

            addView(
                StadiumBackground(this@MainActivity),

                FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.MATCH_PARENT
                )
            )
        }
    }

    // BOTÕES

    private fun makeButton(
        title: String,
        subtitle: String,
        color: Int,
        action: () -> Unit
    ): LinearLayout {

        return LinearLayout(this).apply {

            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER

            setPadding(
                dp(10),
                dp(12),
                dp(10),
                dp(12)
            )

            this.background = panel(color, 12, gold)

            isClickable = true
            isFocusable = true

            addView(
                makeText(
                    title,
                    23f,
                    gold,
                    true
                )
            )

            addView(
                makeText(
                    subtitle,
                    13f
                )
            )

            setOnClickListener {
                try {
                    action()
                } catch (e: Exception) {
                    showMessage(
                        "Erro",
                        e.message ?: "Erro inesperado"
                    )
                }
            }
        }
    }

    // TELA PRINCIPAL

    private fun showMainScreen() {

        val background = createBackground()

        val scroll = ScrollView(this)

        val content = LinearLayout(this).apply {

            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL

            setPadding(
                dp(14),
                dp(24),
                dp(14),
                dp(20)
            )
        }

        // LOGOTIPO

        val logo = makeText(
            "EA SPORTS   FIFA 15",
            34f,
            Color.WHITE,
            true
        )

        logo.setShadowLayer(
            dp(5).toFloat(),
            2f,
            2f,
            gold
        )

        content.addView(
            logo,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                dp(90)
            )
        )

        content.addView(
            makeText(
                "ULTIMATE TEAM",
                18f,
                gold,
                true
            )
        )

        // FRASE PRINCIPAL

        val slogan = makeText(
            "O futebol mais real,\nagora no Android!",
            21f,
            Color.WHITE,
            true
        )

        slogan.setPadding(
            0,
            dp(20),
            0,
            dp(25)
        )

        content.addView(slogan)

        // MENU HORIZONTAL

        val horizontal = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
        }

        val menu = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }

        val buttons = listOf(
            Triple(
                "⚽\nJogar Agora",
                "Entre em campo!",
                red
            ),
            Triple(
                "🧩\nPatches",
                "Explore os patches!",
                Color.rgb(25, 37, 45)
            ),
            Triple(
                "☷\nConfigurações",
                "Ajuste sua experiência!",
                Color.rgb(25, 37, 45)
            ),
            Triple(
                "📁\nAdicionar Arquivo",
                "Selecione o jogo!",
                Color.rgb(25, 37, 45)
            ),
            Triple(
                "➜\nSair",
                "Fechar o aplicativo.",
                Color.rgb(25, 37, 45)
            )
        )

        for ((index, item) in buttons.withIndex()) {

            val action: () -> Unit = when (index) {

                0 -> {
                    {
                        checkGameFiles()

                        if (gameFilesFound) {

                            showMessage(
                                "FIFA 15",
                                "Arquivos principais encontrados.\n\n" +
                                "O runtime Xbox 360 ainda precisa ser integrado."
                            )

                        } else {

                            showMessage(
                                "FIFA 15",
                                "Selecione a pasta original do jogo em Adicionar Arquivo."
                            )
                        }
                    }
                }

                1 -> {
                    {
                        showMessage(
                            "Patches",
                            "Gerenciador de patches FIFA 15 em desenvolvimento."
                        )
                    }
                }

                2 -> {
                    {
                        showMessage(
                            "Configurações",
                            "Configurações gráficas e de áudio."
                        )
                    }
                }

                3 -> {
                    {
                        showFolderScreen()
                    }
                }

                else -> {
                    {
                        finish()
                    }
                }
            }

            val button = makeButton(
                item.first,
                item.second,
                item.third,
                action
            )

            menu.addView(
                button,

                LinearLayout.LayoutParams(
                    dp(150),
                    dp(112)
                ).apply {
                    setMargins(
                        dp(5),
                        dp(8),
                        dp(5),
                        dp(8)
                    )
                }
            )
        }

        horizontal.addView(menu)

        content.addView(
            horizontal,

            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            )
        )

        // STATUS DA PASTA

        val status = when {

            gameFolder == null ->
                "NENHUMA PASTA SELECIONADA"

            gameFilesFound ->
                "✓ ARQUIVOS PRINCIPAIS ENCONTRADOS"

            else ->
                "⚠ PASTA SELECIONADA - VERIFICAÇÃO INCOMPLETA"
        }

        val statusPanel = TextView(this).apply {

            text = status
            textSize = 13f
            gravity = Gravity.CENTER
            setTextColor(gold)

            this.background = panel(
                Color.argb(190, 10, 19, 27),
                10,
                gold
            )

            setPadding(
                dp(12),
                dp(15),
                dp(12),
                dp(15)
            )
        }

        content.addView(
            statusPanel,

            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                setMargins(
                    0,
                    dp(25),
                    0,
                    dp(10)
                )
            }
        )

        scroll.addView(content)

        background.addView(
            scroll,

            FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT
            )
        )

        setContentView(background)
    }

    // TELA ADICIONAR ARQUIVO

    private fun showFolderScreen() {

        val background = createBackground()

        val container = LinearLayout(this).apply {

            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER

            setPadding(
                dp(22),
                dp(25),
                dp(22),
                dp(25)
            )
        }

        val panelLayout = LinearLayout(this).apply {

            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER

            setPadding(
                dp(18),
                dp(25),
                dp(18),
                dp(25)
            )

            // Correção: referência explícita ao background da View.
            this.background = panel(
                Color.argb(235, 15, 25, 34),
                18,
                gold
            )
        }

        panelLayout.addView(
            makeText(
                "EA SPORTS",
                35f,
                gold,
                true
            )
        )

        panelLayout.addView(
            makeText(
                "FIFA 15",
                42f,
                Color.WHITE,
                true
            )
        )

        panelLayout.addView(
            makeText(
                "━━━━━━━━━━━━━━━━",
                15f,
                gold
            )
        )

        panelLayout.addView(
            makeText(
                "FIFA 15",
                17f,
                gold,
                true
            )
        )

        val description = makeText(
            "\nSelecione a pasta que contém os arquivos originais do FIFA 15 de Xbox 360.\n",
            17f
        )

        description.setPadding(
            dp(5),
            dp(15),
            dp(5),
            dp(15)
        )

        panelLayout.addView(description)

        val select = makeButton(
            "📁 SELECIONAR PASTA DO JOGO",
            "Escolha a pasta FIFA15",
            red
        ) {
            selectGameFolder()
        }

        panelLayout.addView(
            select,

            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                dp(85)
            )
        )

        panelLayout.addView(
            makeText(
                "\nArquivos suportados: .iso, .xex ou pasta extraída",
                12f,
                Color.LTGRAY
            )
        )

        container.addView(
            panelLayout,

            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            )
        )

        val back = makeButton(
            "VOLTAR",
            "Retornar ao menu principal",
            Color.rgb(30, 42, 52)
        ) {
            showMainScreen()
        }

        container.addView(
            back,

            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                dp(75)
            ).apply {
                setMargins(
                    0,
                    dp(18),
                    0,
                    0
                )
            }
        )

        background.addView(
            container,

            FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT
            )
        )

        setContentView(background)
    }

    // SELEÇÃO DE PASTA

    private fun selectGameFolder() {

        val intent = Intent(
            Intent.ACTION_OPEN_DOCUMENT_TREE
        ).apply {

            addFlags(
                Intent.FLAG_GRANT_READ_URI_PERMISSION or
                Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
                Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
            )
        }

        startActivityForResult(intent, 100)
    }

    // SELEÇÃO DE ARQUIVO

    private fun selectGameFile() {

        val intent = Intent(
            Intent.ACTION_OPEN_DOCUMENT
        ).apply {

            type = "*/*"

            addCategory(
                Intent.CATEGORY_OPENABLE
            )

            addFlags(
                Intent.FLAG_GRANT_READ_URI_PERMISSION
            )
        }

        startActivityForResult(intent, 101)
    }

    // RESULTADO DA SELEÇÃO

    @Deprecated("Compatibilidade com seletor de arquivos")
    override fun onActivityResult(
        requestCode: Int,
        resultCode: Int,
        data: Intent?
    ) {

        super.onActivityResult(
            requestCode,
            resultCode,
            data
        )

        if (resultCode != RESULT_OK || data?.data == null) {
            return
        }

        val uri = data.data!!

        try {

            if (requestCode == 100) {

                val flags = data.flags and (
                    Intent.FLAG_GRANT_READ_URI_PERMISSION or
                    Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                )

                if (flags != 0) {

                    contentResolver.takePersistableUriPermission(
                        uri,
                        flags
                    )
                }

                gameFolder = uri

                prefs.edit()
                    .putString(
                        "game_folder",
                        uri.toString()
                    )
                    .apply()

                checkGameFiles()

                showMainScreen()

            } else if (requestCode == 101) {

                showMessage(
                    "Arquivo selecionado",
                    "Arquivo:\n$uri\n\n" +
                    "O arquivo foi selecionado, mas ainda não foi carregado pelo runtime."
                )
            }

        } catch (e: Exception) {

            showMessage(
                "Erro",
                e.message ?: "Não foi possível selecionar o arquivo."
            )
        }
    }

    // VERIFICAÇÃO DOS ARQUIVOS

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
            found.any {
                it.equals("default.xex", true)
            } &&
            found.any {
                it.equals("data", true)
            }
    }

    // MENSAGENS

    private fun showMessage(
        title: String,
        message: String
    ) {

        AlertDialog.Builder(this)
            .setTitle(title)
            .setMessage(message)
            .setPositiveButton("OK", null)
            .show()
    }

    // BOTÃO VOLTAR DO ANDROID

    @Deprecated("Compatibilidade Android")
    override fun onBackPressed() {
        showMainScreen()
    }
}

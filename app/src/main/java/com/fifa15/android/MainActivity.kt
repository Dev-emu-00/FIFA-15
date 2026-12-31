package com.fifa15.android

import android.app.Activity
import android.app.AlertDialog
import android.os.Bundle
import android.content.Intent
import android.content.Context
import android.content.ClipData
import android.content.ClipboardManager
import android.content.pm.ActivityInfo
import android.net.Uri
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.LinearGradient
import android.graphics.Shader
import android.graphics.drawable.GradientDrawable
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document
import android.view.Gravity
import android.view.ViewGroup
import android.widget.*
import java.io.ByteArrayOutputStream

class MainActivity : Activity() {

    companion object {
        val nativeLibraryLoaded: Boolean = try {
            System.loadLibrary("fifa15")
            true
        } catch (e: UnsatisfiedLinkError) {
            false
        } catch (e: Exception) {
            false
        }

        private const val MAX_XEX_SIZE = 128L * 1024L * 1024L
        private const val MAX_PE_SIZE = 128L * 1024L * 1024L

        private const val REQUEST_SELECT_FOLDER = 100
        private const val REQUEST_EXPORT_PE = 101
    }

    // FUNÇÕES NATIVAS

    external fun analyzeHeader(input: ByteArray): String

    external fun reconstructImage(input: ByteArray): ByteArray?

    external fun analyzePowerPcImage(input: ByteArray): String

    private val prefs by lazy {
        getSharedPreferences("FIFA15", Context.MODE_PRIVATE)
    }

    private var gameFolder: Uri? = null
    private var gameFilesFound = false
    private var showingFolderScreen = true

    private var lastAnalyzedXex: Uri? = null
    private var exportInProgress = false
    private var powerPcAnalysisInProgress = false

    private val gold = Color.rgb(224, 185, 91)
    private val red = Color.rgb(157, 28, 28)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE

        window.statusBarColor = Color.rgb(7, 13, 23)
        window.navigationBarColor = Color.rgb(7, 13, 23)

        val saved = prefs.getString("game_folder", null)

        if (!saved.isNullOrEmpty()) {
            try {
                gameFolder = Uri.parse(saved)
                checkGameFiles()
                showingFolderScreen = false
                showMainScreen()
            } catch (_: Exception) {
                gameFolder = null
                gameFilesFound = false
                prefs.edit().remove("game_folder").apply()
                showFolderScreen()
            }
        } else {
            showFolderScreen()
        }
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

    private class StadiumBackground(context: Context) :
        android.view.View(context) {

        private val paint = Paint(Paint.ANTI_ALIAS_FLAG)

        private fun dp(value: Int): Int {
            return (value * resources.displayMetrics.density).toInt()
        }

        override fun onDraw(canvas: Canvas) {
            super.onDraw(canvas)

            val w = width.toFloat()
            val h = height.toFloat()

            paint.shader = LinearGradient(
                0f, 0f, 0f, h,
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

            setPadding(dp(10), dp(12), dp(10), dp(12))

            this.background = panel(color, 12, gold)

            isClickable = true
            isFocusable = true

            addView(makeText(title, 23f, gold, true))
            addView(makeText(subtitle, 13f))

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

        showingFolderScreen = false

        val background = createBackground()
        val scroll = ScrollView(this)

        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
            setPadding(dp(14), dp(24), dp(14), dp(20))
        }

        val logo = makeText(
            "EA SPORTS   FIFA 15",
            34f,
            Color.WHITE,
            true
        )

        logo.setShadowLayer(dp(5).toFloat(), 2f, 2f, gold)

        content.addView(
            logo,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                dp(90)
            )
        )

        content.addView(
            makeText("ULTIMATE TEAM", 18f, gold, true)
        )

        val slogan = makeText(
            "O futebol mais real,\nagora no Android!",
            21f,
            Color.WHITE,
            true
        )

        slogan.setPadding(0, dp(20), 0, dp(25))
        content.addView(slogan)

        val horizontal = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
        }

        val menu = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }

        val buttons = listOf(
            Triple("⚽\nJogar Agora", "Analisar o jogo!", red),
            Triple("🧩\nPatches", "Explore os patches!", Color.rgb(25, 37, 45)),
            Triple("☷\nConfigurações", "Ajuste sua experiência!", Color.rgb(25, 37, 45)),
            Triple("📁\nAdicionar Arquivo", "Selecione o jogo!", Color.rgb(25, 37, 45)),
            Triple("➜\nSair", "Fechar o aplicativo.", Color.rgb(25, 37, 45))
        )

        for ((index, item) in buttons.withIndex()) {

            val action: () -> Unit = when (index) {

                0 -> {
                    { analyzeGameExecutable() }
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
                            checkNativeLibrary()
                        )
                    }
                }

                3 -> {
                    { showFolderScreen() }
                }

                else -> {
                    { finish() }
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
                    setMargins(dp(5), dp(8), dp(5), dp(8))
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

            setPadding(dp(12), dp(15), dp(12), dp(15))
        }

        content.addView(
            statusPanel,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                setMargins(0, dp(25), 0, dp(10))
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

    // TELA DE SELEÇÃO DA PASTA

    private fun showFolderScreen() {

        showingFolderScreen = true

        val background = createBackground()

        val container = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(dp(22), dp(20), dp(22), dp(20))
        }

        val panelLayout = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(dp(18), dp(20), dp(18), dp(20))

            this.background = panel(
                Color.argb(235, 15, 25, 34),
                18,
                gold
            )
        }

        panelLayout.addView(makeText("EA SPORTS", 35f, gold, true))
        panelLayout.addView(makeText("FIFA 15", 42f, Color.WHITE, true))
        panelLayout.addView(makeText("━━━━━━━━━━━━━━━━", 15f, gold))

        panelLayout.addView(
            makeText(
                "SELECIONAR PASTA DO JOGO",
                19f,
                gold,
                true
            )
        )

        val description = makeText(
            "Selecione a pasta que contém os arquivos originais do FIFA 15 de Xbox 360.",
            17f
        )

        description.setPadding(dp(5), dp(15), dp(5), dp(15))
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
                "Arquivos suportados: pasta extraída com default.xex e data",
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

        background.addView(
            container,
            FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT
            )
        )

        setContentView(background)
    }

    // SELEÇÃO DA PASTA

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

        startActivityForResult(intent, REQUEST_SELECT_FOLDER)
    }

    // SELEÇÃO DO LOCAL PARA EXPORTAR

    private fun selectExportLocation() {

        if (lastAnalyzedXex == null) {
            showMessage(
                "Exportação",
                "Primeiro analise o arquivo default.xex."
            )
            return
        }

        val intent = Intent(
            Intent.ACTION_CREATE_DOCUMENT
        ).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "application/octet-stream"
            putExtra(
                Intent.EXTRA_TITLE,
                "default_reconstructed.exe"
            )
        }

        startActivityForResult(
            intent,
            REQUEST_EXPORT_PE
        )
    }

    // RESULTADO DOS SELETORES

    @Deprecated("Compatibilidade com seletor de arquivos")
    override fun onActivityResult(
        requestCode: Int,
        resultCode: Int,
        data: Intent?
    ) {
        super.onActivityResult(requestCode, resultCode, data)

        if (resultCode != RESULT_OK || data?.data == null) {
            return
        }

        val uri = data.data!!

        try {

            when (requestCode) {

                REQUEST_SELECT_FOLDER -> {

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
                        .putString("game_folder", uri.toString())
                        .apply()

                    try {
                        checkGameFiles()
                    } catch (_: Exception) {
                        gameFilesFound = false
                    }

                    showMainScreen()
                }

                REQUEST_EXPORT_PE -> {
                    exportReconstructedImage(uri)
                }
            }

        } catch (e: Exception) {
            showMessage(
                "Erro",
                e.message ?: "Não foi possível concluir a operação."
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
            arrayOf(Document.COLUMN_DISPLAY_NAME),
            null,
            null,
            null
        )?.use { cursor ->

            val index = cursor.getColumnIndex(
                Document.COLUMN_DISPLAY_NAME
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

    // LOCALIZAR DEFAULT.XEX

    private fun findDefaultXex(treeUri: Uri): Uri? {

        val treeDocumentId =
            DocumentsContract.getTreeDocumentId(treeUri)

        val childrenUri =
            DocumentsContract.buildChildDocumentsUriUsingTree(
                treeUri,
                treeDocumentId
            )

        var xexUri: Uri? = null

        contentResolver.query(
            childrenUri,
            arrayOf(
                Document.COLUMN_DOCUMENT_ID,
                Document.COLUMN_DISPLAY_NAME
            ),
            null,
            null,
            null
        )?.use { cursor ->

            val idIndex = cursor.getColumnIndex(
                Document.COLUMN_DOCUMENT_ID
            )

            val nameIndex = cursor.getColumnIndex(
                Document.COLUMN_DISPLAY_NAME
            )

            while (cursor.moveToNext()) {

                if (idIndex >= 0 && nameIndex >= 0) {

                    val name = cursor.getString(nameIndex)

                    if (name.equals("default.xex", ignoreCase = true)) {

                        val documentId = cursor.getString(idIndex)

                        xexUri =
                            DocumentsContract.buildDocumentUriUsingTree(
                                treeUri,
                                documentId
                            )

                        break
                    }
                }
            }
        }

        return xexUri
    }

    // LER O ARQUIVO XEX COMPLETO

    private fun readCompleteXex(uri: Uri): ByteArray {

        val output = ByteArrayOutputStream()
        val buffer = ByteArray(64 * 1024)

        var totalRead = 0L

        contentResolver.openInputStream(uri)?.use { input ->

            while (true) {

                val count = input.read(buffer)

                if (count == -1) {
                    break
                }

                if (count == 0) {
                    continue
                }

                totalRead += count.toLong()

                if (totalRead > MAX_XEX_SIZE) {
                    throw IllegalStateException(
                        "O arquivo ultrapassa o limite de segurança de 128 MiB."
                    )
                }

                output.write(buffer, 0, count)
            }

        } ?: throw IllegalStateException(
            "Não foi possível abrir default.xex."
        )

        return output.toByteArray()
    }

    // ANÁLISE DO DEFAULT.XEX

    private fun analyzeGameExecutable() {

        val treeUri = gameFolder

        if (treeUri == null) {
            showMessage(
                "FIFA 15",
                "Selecione primeiro a pasta do jogo."
            )
            return
        }

        if (!nativeLibraryLoaded) {
            showMessage(
                "Erro",
                "A biblioteca libfifa15.so não está carregada."
            )
            return
        }

        val selectedXex = try {
            findDefaultXex(treeUri)
        } catch (e: Exception) {
            showMessage(
                "Erro",
                e.message ?: "Não foi possível localizar default.xex."
            )
            return
        }

        if (selectedXex == null) {
            showMessage(
                "FIFA 15",
                "Não foi encontrado default.xex na pasta selecionada."
            )
            return
        }

        lastAnalyzedXex = selectedXex

        val progress = AlertDialog.Builder(this)
            .setTitle("Analisando FIFA 15")
            .setMessage(
                "Lendo o arquivo default.xex completo...\n\n" +
                    "Aguarde. Esta operação pode levar alguns instantes."
            )
            .setCancelable(false)
            .create()

        progress.show()

        Thread {

            try {

                val xexBytes = readCompleteXex(selectedXex)

                if (xexBytes.size < 24) {
                    throw IllegalStateException(
                        "O arquivo default.xex é muito pequeno para uma análise XEX."
                    )
                }

                val result = analyzeHeader(xexBytes)

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()
                    showAnalysisDialog(result)
                }

            } catch (e: UnsatisfiedLinkError) {

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()

                    showMessage(
                        "Erro JNI",
                        "A função analyzeHeader não foi encontrada na biblioteca nativa.\n\n" +
                            (e.message ?: "")
                    )
                }

            } catch (e: OutOfMemoryError) {

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()

                    showMessage(
                        "Memória insuficiente",
                        "Não há memória suficiente para analisar o arquivo XEX."
                    )
                }

            } catch (e: Exception) {

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()

                    showMessage(
                        "Erro na análise",
                        e.message ?: "Não foi possível analisar o arquivo."
                    )
                }
            }

        }.start()
    }

    // JANELA DA ANÁLISE XEX2

    private fun showAnalysisDialog(result: String) {

        val textView = TextView(this).apply {
            text = result
            textSize = 14f
            setTextColor(Color.WHITE)
            setPadding(dp(14), dp(12), dp(14), dp(12))
            gravity = Gravity.START
            setTextIsSelectable(true)
        }

        val scrollView = ScrollView(this).apply {
            addView(
                textView,
                ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT
                )
            )

            setBackgroundColor(Color.rgb(24, 34, 43))
        }

        val dialog = AlertDialog.Builder(this)
            .setTitle("Análise nativa do FIFA 15")
            .setView(scrollView)
            .setPositiveButton("ANALISAR POWERPC", null)
            .setNeutralButton("COPIAR TUDO", null)
            .setNegativeButton("EXPORTAR PE", null)
            .create()

        dialog.setOnShowListener {

            dialog.getButton(AlertDialog.BUTTON_POSITIVE)
                ?.setOnClickListener {
                    dialog.dismiss()
                    analyzePowerPcExecutable()
                }

            dialog.getButton(AlertDialog.BUTTON_NEUTRAL)
                ?.setOnClickListener {

                    try {
                        val clipboard =
                            getSystemService(Context.CLIPBOARD_SERVICE)
                                as ClipboardManager

                        val clip = ClipData.newPlainText(
                            "Análise nativa do FIFA 15",
                            result
                        )

                        clipboard.setPrimaryClip(clip)

                        Toast.makeText(
                            this,
                            "Relatório completo copiado!",
                            Toast.LENGTH_SHORT
                        ).show()

                    } catch (e: Exception) {

                        showMessage(
                            "Erro ao copiar",
                            e.message ?: "Não foi possível copiar o relatório."
                        )
                    }
                }

            dialog.getButton(AlertDialog.BUTTON_NEGATIVE)
                ?.setOnClickListener {
                    dialog.dismiss()
                    selectExportLocation()
                }
        }

        dialog.show()
    }

    // ANÁLISE ESTÁTICA POWERPC

    private fun analyzePowerPcExecutable() {

        if (powerPcAnalysisInProgress) {
            return
        }

        val source = lastAnalyzedXex

        if (source == null) {
            showMessage(
                "Análise PowerPC",
                "Primeiro analise o arquivo default.xex."
            )
            return
        }

        if (!nativeLibraryLoaded) {
            showMessage(
                "Erro",
                "A biblioteca nativa libfifa15.so não está carregada."
            )
            return
        }

        powerPcAnalysisInProgress = true

        val progress = AlertDialog.Builder(this)
            .setTitle("Analisando código PowerPC")
            .setMessage(
                "Reconstruindo a imagem PE e examinando as instruções PowerPC.\n\n" +
                    "Aguarde. Não feche o aplicativo."
            )
            .setCancelable(false)
            .create()

        progress.show()

        Thread {

            try {

                val xexBytes = readCompleteXex(source)

                val reconstructed = reconstructImage(xexBytes)
                    ?: throw IllegalStateException(
                        "Não foi possível reconstruir a imagem PE."
                    )

                if (reconstructed.isEmpty()) {
                    throw IllegalStateException(
                        "A imagem PE reconstruída está vazia."
                    )
                }

                if (reconstructed.size.toLong() > MAX_PE_SIZE) {
                    throw IllegalStateException(
                        "A imagem PE ultrapassa o limite de 128 MiB."
                    )
                }

                if (!validatePeOutput(reconstructed)) {
                    throw IllegalStateException(
                        "A imagem reconstruída não passou pela validação MZ/PE."
                    )
                }

                val report = analyzePowerPcImage(reconstructed)

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()
                    powerPcAnalysisInProgress = false

                    showPowerPcReport(report)
                }

            } catch (e: UnsatisfiedLinkError) {

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()
                    powerPcAnalysisInProgress = false

                    showMessage(
                        "Erro JNI",
                        "A função analyzePowerPcImage ou outra função nativa não foi encontrada.\n\n" +
                            "Verifique se o native-lib.cpp foi atualizado e recompilado.\n\n" +
                            (e.message ?: "")
                    )
                }

            } catch (e: OutOfMemoryError) {

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()
                    powerPcAnalysisInProgress = false

                    showMessage(
                        "Memória insuficiente",
                        "O Android não conseguiu reservar memória suficiente para analisar a imagem PowerPC."
                    )
                }

            } catch (e: Exception) {

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()
                    powerPcAnalysisInProgress = false

                    showMessage(
                        "Erro na análise PowerPC",
                        e.message ?: "Não foi possível analisar as instruções PowerPC."
                    )
                }
            }

        }.start()
    }

    // RELATÓRIO POWERPC

    private fun showPowerPcReport(result: String) {

        val textView = TextView(this).apply {
            text = result
            textSize = 14f
            setTextColor(Color.WHITE)
            setPadding(dp(14), dp(12), dp(14), dp(12))
            gravity = Gravity.START
            setTextIsSelectable(true)
        }

        val scrollView = ScrollView(this).apply {
            addView(
                textView,
                ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT
                )
            )

            setBackgroundColor(Color.rgb(24, 34, 43))
        }

        val dialog = AlertDialog.Builder(this)
            .setTitle("Análise estática PowerPC")
            .setView(scrollView)
            .setPositiveButton("OK", null)
            .setNeutralButton("COPIAR RELATÓRIO", null)
            .create()

        dialog.setOnShowListener {

            dialog.getButton(AlertDialog.BUTTON_NEUTRAL)
                ?.setOnClickListener {

                    try {
                        val clipboard =
                            getSystemService(Context.CLIPBOARD_SERVICE)
                                as ClipboardManager

                        val clip = ClipData.newPlainText(
                            "Análise PowerPC FIFA 15",
                            result
                        )

                        clipboard.setPrimaryClip(clip)

                        Toast.makeText(
                            this,
                            "Relatório PowerPC copiado!",
                            Toast.LENGTH_SHORT
                        ).show()

                    } catch (e: Exception) {

                        showMessage(
                            "Erro ao copiar",
                            e.message ?: "Não foi possível copiar o relatório."
                        )
                    }
                }
        }

        dialog.show()
    }

    // EXPORTAR IMAGEM PE RECONSTRUÍDA

    private fun exportReconstructedImage(destination: Uri) {

        if (exportInProgress) {
            return
        }

        val source = lastAnalyzedXex

        if (source == null) {
            showMessage(
                "Exportação",
                "Nenhum arquivo XEX foi selecionado."
            )
            return
        }

        if (!nativeLibraryLoaded) {
            showMessage(
                "Erro",
                "A biblioteca nativa não está carregada."
            )
            return
        }

        exportInProgress = true

        val progress = AlertDialog.Builder(this)
            .setTitle("Reconstruindo imagem PE")
            .setMessage(
                "Descriptografando e reconstruindo a imagem do FIFA 15.\n\n" +
                    "Não feche o aplicativo durante a operação."
            )
            .setCancelable(false)
            .create()

        progress.show()

        Thread {

            try {

                val xexBytes = readCompleteXex(source)

                val reconstructed = reconstructImage(xexBytes)
                    ?: throw IllegalStateException(
                        "A biblioteca nativa não conseguiu reconstruir a imagem."
                    )

                if (reconstructed.isEmpty()) {
                    throw IllegalStateException(
                        "A imagem reconstruída está vazia."
                    )
                }

                if (reconstructed.size.toLong() > MAX_PE_SIZE) {
                    throw IllegalStateException(
                        "A imagem reconstruída ultrapassa o limite de 128 MiB."
                    )
                }

                if (!validatePeOutput(reconstructed)) {
                    throw IllegalStateException(
                        "A imagem reconstruída não passou pela verificação básica MZ/PE. O arquivo não será salvo."
                    )
                }

                contentResolver.openOutputStream(
                    destination,
                    "w"
                )?.use { output ->

                    output.write(reconstructed)
                    output.flush()

                } ?: throw IllegalStateException(
                    "Não foi possível criar o arquivo de destino."
                )

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()
                    exportInProgress = false

                    showMessage(
                        "Exportação concluída",
                        "A imagem PE reconstruída foi salva com sucesso.\n\n" +
                            "Nome: default_reconstructed.exe\n" +
                            "Tamanho: ${reconstructed.size} bytes\n\n" +
                            "Atenção: o arquivo ainda precisa de análise PE completa e tradução PowerPC pelo XenonRecomp."
                    )
                }

            } catch (e: UnsatisfiedLinkError) {

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()
                    exportInProgress = false

                    showMessage(
                        "Erro JNI",
                        "A função reconstructImage não foi encontrada em libfifa15.so.\n\n" +
                            "Atualize o native-lib.cpp e recompile o APK.\n\n" +
                            (e.message ?: "")
                    )
                }

            } catch (e: OutOfMemoryError) {

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()
                    exportInProgress = false

                    showMessage(
                        "Memória insuficiente",
                        "O Android não conseguiu reservar memória suficiente para reconstruir a imagem."
                    )
                }

            } catch (e: Exception) {

                runOnUiThread {

                    if (isFinishing || isDestroyed) {
                        return@runOnUiThread
                    }

                    progress.dismiss()
                    exportInProgress = false

                    showMessage(
                        "Erro na exportação",
                        e.message ?: "Não foi possível exportar a imagem."
                    )
                }
            }

        }.start()
    }

    // VALIDAÇÃO BÁSICA MZ/PE

    private fun validatePeOutput(image: ByteArray): Boolean {

        if (image.size < 0x40) {
            return false
        }

        if (image[0] != 'M'.code.toByte() ||
            image[1] != 'Z'.code.toByte()) {
            return false
        }

        val peOffset =
            (image[0x3C].toLong() and 0xFF) or
                ((image[0x3D].toLong() and 0xFF) shl 8) or
                ((image[0x3E].toLong() and 0xFF) shl 16) or
                ((image[0x3F].toLong() and 0xFF) shl 24)

        if (peOffset < 0 || peOffset > image.size.toLong() - 4L) {
            return false
        }

        val offset = peOffset.toInt()

        return image[offset] == 'P'.code.toByte() &&
            image[offset + 1] == 'E'.code.toByte() &&
            image[offset + 2] == 0.toByte() &&
            image[offset + 3] == 0.toByte()
    }

    // VERIFICAÇÃO DA BIBLIOTECA NATIVA

    private fun checkNativeLibrary(): String {

        return if (nativeLibraryLoaded) {

            "Biblioteca nativa libfifa15.so carregada com sucesso.\n\n" +
                "Arquitetura esperada: ARM64.\n\n" +
                "Funções utilizadas:\n" +
                "- analyzeHeader()\n" +
                "- reconstructImage()\n" +
                "- analyzePowerPcImage()\n\n" +
                "Reconstrução PE: disponível.\n" +
                "Análise estática PowerPC: disponível quando implementada na biblioteca nativa.\n\n" +
                "XenonRecomp e o ambiente de execução ainda precisam ser integrados."

        } else {

            "Erro: biblioteca libfifa15.so não encontrada.\n\n" +
                "Verifique a compilação C++ e a inclusão no APK."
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

    // BOTÃO VOLTAR

    @Deprecated("Compatibilidade Android")
    override fun onBackPressed() {

        if (showingFolderScreen) {
            finish()
        } else {
            showFolderScreen()
        }
    }
}

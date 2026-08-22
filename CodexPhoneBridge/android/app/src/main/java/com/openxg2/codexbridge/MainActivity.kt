package com.openxg2.codexbridge

import android.os.Bundle
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import java.util.concurrent.Executors

class MainActivity : AppCompatActivity() {
    private val client = BridgeClient()
    private val worker = Executors.newSingleThreadExecutor()
    private val preferences by lazy { getSharedPreferences("bridge", MODE_PRIVATE) }
    private lateinit var baseUrl: EditText
    private lateinit var pairCode: EditText
    private lateinit var taskId: EditText
    private lateinit var message: EditText
    private lateinit var output: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        client.setToken(preferences.getString("token", null))
        setContentView(buildUi())
    }

    private fun buildUi(): View {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(24, 24, 24, 12)
        }
        fun field(hint: String, value: String = ""): EditText = EditText(this).apply {
            this.hint = hint
            setText(value)
            setSingleLine(true)
        }
        root.addView(TextView(this).apply { text = "CODEX PHONE BRIDGE"; textSize = 22f })
        root.addView(TextView(this).apply { text = "Use the PC's Tailscale address or localhost while testing." })
        baseUrl = field("Bridge URL", preferences.getString("baseUrl", "https://your-machine.tailnet.ts.net") ?: "https://your-machine.tailnet.ts.net")
        pairCode = field("6-digit pairing code")
        root.addView(baseUrl)
        root.addView(pairCode)
        root.addView(Button(this).apply { text = "Pair / Refresh tasks"; setOnClickListener { pairAndLoad() } })
        taskId = field("Task id")
        root.addView(taskId)
        root.addView(LinearLayout(this).apply {
            val buttons = listOf("CONTINUE", "STATUS", "STOP", "APPROVE")
            buttons.forEach { command -> addView(Button(this@MainActivity).apply {
                text = command
                setOnClickListener { runAction { client.command(url(), task(), command) } }
            }) }
        })
        message = field("Reply to the task")
        root.addView(message)
        root.addView(Button(this).apply { text = "Send reply"; setOnClickListener {
            val text = message.text.toString().trim()
            if (text.isNotEmpty()) runAction { client.sendMessage(url(), task(), text) }
        } })
        output = TextView(this).apply { textSize = 14f; setPadding(0, 16, 0, 16) }
        root.addView(ScrollView(this).apply { addView(output) }, LinearLayout.LayoutParams(-1, 0, 1f))
        return root
    }

    private fun pairAndLoad() = runAction {
        preferences.edit().putString("baseUrl", url()).apply()
        val tasks = try {
            client.listTasks(url())
        } catch (error: BridgeHttpException) {
            if (error.statusCode != 401) throw error
            client.clearToken()
            preferences.edit().remove("token").apply()
            val code = pairCode.text.toString().trim()
            require(code.length == 6) { "Saved pairing expired. Enter the current six-digit pairing code from the bridge host." }
            val token = client.pair(url(), code)
            client.setToken(token)
            preferences.edit().putString("token", token).apply()
            client.listTasks(url())
        }
        tasks.firstOrNull()?.let { taskId.setText(it.id); client.history(url(), it.id).forEach(::showEvent); client.stream(url(), it.id, 0, ::showEvent) }
        "Loaded ${tasks.size} task(s)"
    }

    private fun runAction(action: () -> String) {
        worker.submit {
            try {
                showText(action())
            } catch (error: BridgeHttpException) {
                if (error.statusCode == 401) {
                    client.clearToken()
                    preferences.edit().remove("token").apply()
                    showText("Authorization expired. Enter the current six-digit pairing code and tap Pair / Refresh tasks.")
                } else {
                    showText("Error: ${error.message}")
                }
            } catch (error: Throwable) {
                showText("Error: ${error.message}")
            }
        }
    }

    private fun showEvent(event: BridgeEvent) = showText("#${event.sequence} ${event.type}\n${event.payload}")
    private fun showText(text: String) = runOnUiThread { output.append("\n$text\n") }
    private fun url() = baseUrl.text.toString().trim()
    private fun task() = taskId.text.toString().trim()
}

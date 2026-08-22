package com.openxg2.codexbridge

import org.json.JSONArray
import org.json.JSONObject
import java.io.BufferedReader
import java.io.InputStreamReader
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import java.nio.charset.StandardCharsets
import java.util.concurrent.Executors
import java.util.UUID

data class BridgeTask(val id: String, val status: String, val updatedAt: String)
data class BridgeEvent(val sequence: Long, val type: String, val payload: String)
class BridgeHttpException(val statusCode: Int, val responseBody: String) : RuntimeException("HTTP $statusCode: $responseBody")

class BridgeClient {
    private val executor = Executors.newCachedThreadPool()
    private var token: String? = null

    fun setToken(value: String?) { token = value }
    fun clearToken() { token = null }

    fun pair(baseUrl: String, code: String): String {
        val deviceName = "Android ${android.os.Build.MODEL ?: "phone"}"
        val response = request(baseUrl, "POST", "/api/v1/pair", "{\"code\":\"${escape(code)}\",\"deviceName\":\"${escape(deviceName)}\"}")
        return JSONObject(response).getString("token")
    }

    fun listTasks(baseUrl: String): List<BridgeTask> {
        val json = JSONObject(request(baseUrl, "GET", "/api/v1/tasks"))
        val tasks = json.getJSONArray("tasks")
        return (0 until tasks.length()).map { task ->
            val item = tasks.getJSONObject(task)
            BridgeTask(item.getString("id"), item.getString("status"), item.getString("updatedAt"))
        }
    }

    fun sendMessage(baseUrl: String, taskId: String, text: String): String =
        request(baseUrl, "POST", "/api/v1/tasks/$taskId/messages", "{\"requestId\":\"${UUID.randomUUID()}\",\"message\":\"${escape(text)}\"}")

    fun command(baseUrl: String, taskId: String, command: String): String =
        request(baseUrl, "POST", "/api/v1/tasks/$taskId/commands", "{\"requestId\":\"${UUID.randomUUID()}\",\"command\":\"$command\"}")

    fun history(baseUrl: String, taskId: String): List<BridgeEvent> {
        val json = JSONObject(request(baseUrl, "GET", "/api/v1/tasks/$taskId"))
        val events = json.getJSONArray("events")
        return parseEvents(events)
    }

    fun stream(baseUrl: String, taskId: String, after: Long, onEvent: (BridgeEvent) -> Unit) {
        executor.submit {
            val connection = open(baseUrl, "GET", "/api/v1/tasks/$taskId/events?after=$after")
            try {
                BufferedReader(InputStreamReader(connection.inputStream, StandardCharsets.UTF_8)).use { reader ->
                    var eventName = "message"
                    var data = ""
                    reader.forEachLine { line ->
                        when {
                            line.startsWith("event: ") -> eventName = line.removePrefix("event: ")
                            line.startsWith("data: ") -> data = line.removePrefix("data: ")
                            line.isEmpty() && data.isNotEmpty() -> {
                                val item = JSONObject(data)
                                onEvent(parseEvent(item, eventName))
                                eventName = "message"
                                data = ""
                            }
                        }
                    }
                }
            } finally {
                connection.disconnect()
            }
        }
    }

    private fun request(baseUrl: String, method: String, path: String, body: String? = null): String {
        val connection = open(baseUrl, method, path)
        try {
            if (body != null) {
                connection.doOutput = true
                connection.outputStream.use { it.write(body.toByteArray(StandardCharsets.UTF_8)) }
            }
            val stream = if (connection.responseCode in 200..299) connection.inputStream else connection.errorStream
            val response = BufferedReader(InputStreamReader(stream, StandardCharsets.UTF_8)).readText()
            if (connection.responseCode !in 200..299) throw BridgeHttpException(connection.responseCode, response)
            return response
        } finally { connection.disconnect() }
    }

    private fun open(baseUrl: String, method: String, path: String): HttpURLConnection {
        val normalized = baseUrl.trimEnd('/')
        val connection = URL("$normalized$path").openConnection() as HttpURLConnection
        connection.requestMethod = method
        connection.connectTimeout = 8000
        connection.readTimeout = if (path.contains("/events")) 0 else 12000
        connection.setRequestProperty("Accept", "application/json")
        connection.setRequestProperty("Content-Type", "application/json")
        token?.let { connection.setRequestProperty("Authorization", "Bearer $it") }
        return connection
    }

    private fun parseEvents(events: JSONArray): List<BridgeEvent> = (0 until events.length()).map { index ->
        val item = events.getJSONObject(index)
        parseEvent(item, item.getString("type"))
    }

    private fun parseEvent(item: JSONObject, fallbackType: String): BridgeEvent =
        BridgeEvent(item.getLong("sequence"), item.optString("type", fallbackType), item.opt("payload")?.toString() ?: "")

    private fun escape(value: String): String = JSONObject.quote(value).removeSurrounding("\"")
}

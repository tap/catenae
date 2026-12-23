// Copyright 2026 Timothy Place
package grin.controller

import android.app.Activity
import android.os.Bundle
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import java.util.concurrent.Executors

class TraceActivity : Activity() {
    private val worker = Executors.newSingleThreadExecutor()
    private var current: Controller? = null

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        val result = TextView(this).apply {
            text = "Connect the test bridge on port 9710. The test sets gain to -6 dB and pan to 0.25."
            textSize = 18f
        }
        val run = Button(this).apply { text = "Run GRIN trace" }
        setContentView(LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            val margin = (24 * resources.displayMetrics.density).toInt()
            setPadding(margin, margin, margin, margin)
            addView(result)
            addView(run)
        })
        run.setOnClickListener {
            run.isEnabled = false
            result.text = "Checking gain, replay, reconnect and pan…"
            val attempt = Controller()
            current = attempt
            worker.execute {
                val report = try {
                    attempt.use { it.run() }
                } catch (error: Exception) {
                    "Failed. " + (error.message ?: error.javaClass.simpleName)
                }
                runOnUiThread {
                    if (!isDestroyed && current === attempt) {
                        current = null
                        result.text = report
                        run.isEnabled = true
                    }
                }
            }
        }
    }

    override fun onDestroy() {
        current?.close()
        current = null
        worker.shutdownNow()
        super.onDestroy()
    }
}

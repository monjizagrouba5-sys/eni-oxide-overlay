package com.eni.oxide.overlay

import android.content.Intent
import android.graphics.Color
import android.net.Uri
import android.os.Bundle
import android.provider.Settings
import android.view.Gravity
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity

class MainActivity : AppCompatActivity() {
    private lateinit var statusText: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(48, 64, 48, 64)
            setBackgroundColor(Color.parseColor("#0F172A"))
        }

        val title = TextView(this).apply {
            text = "ENI Oxide Overlay"
            textSize = 24f
            setTextColor(Color.WHITE)
            setPadding(0, 0, 0, 16)
        }

        statusText = TextView(this).apply {
            text = "الحالة: متوقف"
            textSize = 16f
            setTextColor(Color.parseColor("#94A3B8"))
            setPadding(0, 0, 0, 40)
        }

        val startBtn = Button(this).apply {
            text = "Start (إظهار النافذة)"
            setOnClickListener { ensureOverlayPermissionAndStart() }
        }

        val onBtn = Button(this).apply {
            text = "ON (تفعيل المود)"
            setOnClickListener { sendAction(FloatingOverlayService.ACTION_MOD_ON) }
        }

        val offBtn = Button(this).apply {
            text = "OFF (إيقاف المود والنافذة)"
            setOnClickListener { sendAction(FloatingOverlayService.ACTION_STOP_ALL) }
        }

        root.addView(title)
        root.addView(statusText)
        root.addView(startBtn)
        root.addView(onBtn)
        root.addView(offBtn)
        setContentView(root)
    }

    override fun onResume() {
        super.onResume()
        if (Settings.canDrawOverlays(this)) {
            statusText.text = "الحالة: الصلاحية مفعلة — جاهز للتشغيل"
        } else {
            statusText.text = "الحالة: بانتظار إذن الظهور فوق التطبيقات"
        }
    }

    private fun ensureOverlayPermissionAndStart() {
        if (!Settings.canDrawOverlays(this)) {
            Toast.makeText(this, "فعّل إذن الظهور فوق التطبيقات ثم ارجع", Toast.LENGTH_LONG).show()
            val intent = Intent(
                Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
                Uri.parse("package:$packageName")
            )
            startActivity(intent)
            return
        }
        sendAction(FloatingOverlayService.ACTION_START)
    }

    private fun sendAction(action: String) {
        if (!Settings.canDrawOverlays(this) && action != FloatingOverlayService.ACTION_STOP_ALL) {
            ensureOverlayPermissionAndStart()
            return
        }
        val intent = Intent(this, FloatingOverlayService::class.java).apply {
            this.action = action
        }
        startService(intent)
        statusText.text = when (action) {
            FloatingOverlayService.ACTION_START -> "الحالة: النافذة العائمة ظاهرة"
            FloatingOverlayService.ACTION_MOD_ON -> "الحالة: المود مفعّل (ON)"
            else -> "الحالة: متوقف (OFF)"
        }
    }
}

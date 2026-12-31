package com.eni.oxide.overlay

import android.app.Service
import android.content.Intent
import android.graphics.Color
import android.graphics.PixelFormat
import android.graphics.drawable.GradientDrawable
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.view.Gravity
import android.view.MotionEvent
import android.view.WindowManager
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import kotlin.math.abs

class FloatingOverlayService : Service() {
    companion object {
        const val ACTION_START = "com.eni.oxide.overlay.ACTION_START"
        const val ACTION_MOD_ON = "com.eni.oxide.overlay.ACTION_MOD_ON"
        const val ACTION_STOP_ALL = "com.eni.oxide.overlay.ACTION_STOP_ALL"
    }

    private var windowManager: WindowManager? = null
    private var bubbleView: TextView? = null
    private var panelView: LinearLayout? = null
    private var panelStatus: TextView? = null
    private var isModOn = false

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_MOD_ON -> {
                isModOn = true
                if (bubbleView == null) createBubble()
                updateBubbleStyle()
                panelStatus?.text = "المود: ON"
                launchOxideBinary()
            }
            ACTION_STOP_ALL -> {
                isModOn = false
                stopOxideBinary()
                stopSelf()
                return START_NOT_STICKY
            }
            else -> {
                if (bubbleView == null) createBubble()
            }
        }
        return START_STICKY
    }

    private fun launchOxideBinary() {
        Thread {
            val ok = RootHelper.deployAndRun(this)
            Handler(mainLooper).post {
                Toast.makeText(
                    this,
                    if (ok) "تم تشغيل oxide_menu بصلاحيات الروت" else "فشل التشغيل — تحقق من الروت أو الملف",
                    Toast.LENGTH_SHORT
                ).show()
            }
        }.start()
    }

    private fun stopOxideBinary() {
        Thread {
            RootHelper.stopOverlay()
        }.start()
    }

    private fun layoutType(): Int =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY
        } else {
            @Suppress("DEPRECATION")
            WindowManager.LayoutParams.TYPE_PHONE
        }

    private fun updateBubbleStyle() {
        bubbleView?.background = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = 40f
            setColor(if (isModOn) Color.parseColor("#E6065F46") else Color.parseColor("#E6111827"))
            setStroke(3, if (isModOn) Color.parseColor("#34D399") else Color.parseColor("#38BDF8"))
        }
    }

    private fun createBubble() {
        windowManager = getSystemService(WINDOW_SERVICE) as WindowManager

        val params = WindowManager.LayoutParams(
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.WRAP_CONTENT,
            layoutType(),
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
            PixelFormat.TRANSLUCENT
        ).apply {
            gravity = Gravity.TOP or Gravity.START
            x = 30
            y = 220
        }

        val bubble = TextView(this).apply {
            text = "ENI"
            setTextColor(Color.WHITE)
            textSize = 14f
            setPadding(36, 20, 36, 20)
        }

        var initialX = 0
        var initialY = 0
        var initialTouchX = 0f
        var initialTouchY = 0f
        var moved = false

        bubble.setOnTouchListener { _, event ->
            when (event.action) {
                MotionEvent.ACTION_DOWN -> {
                    initialX = params.x
                    initialY = params.y
                    initialTouchX = event.rawX
                    initialTouchY = event.rawY
                    moved = false
                    true
                }
                MotionEvent.ACTION_MOVE -> {
                    val dx = (event.rawX - initialTouchX).toInt()
                    val dy = (event.rawY - initialTouchY).toInt()
                    if (abs(dx) > 12 || abs(dy) > 12) moved = true
                    params.x = (initialX + dx).coerceAtLeast(0)
                    params.y = (initialY + dy).coerceAtLeast(0)
                    windowManager?.updateViewLayout(bubble, params)
                    true
                }
                MotionEvent.ACTION_UP -> {
                    if (!moved) togglePanel()
                    true
                }
                else -> false
            }
        }

        windowManager?.addView(bubble, params)
        bubbleView = bubble
        updateBubbleStyle()
    }

    private fun togglePanel() {
        if (panelView != null) {
            removePanel()
            return
        }

        val params = WindowManager.LayoutParams(
            560,
            WindowManager.LayoutParams.WRAP_CONTENT,
            layoutType(),
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
            PixelFormat.TRANSLUCENT
        ).apply {
            gravity = Gravity.TOP or Gravity.START
            x = 120
            y = 220
        }

        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(24, 24, 24, 24)
            background = GradientDrawable().apply {
                cornerRadius = 28f
                setColor(Color.parseColor("#F20F172A"))
                setStroke(2, Color.parseColor("#38BDF8"))
            }
        }

        panelStatus = TextView(this).apply {
            text = if (isModOn) "المود: ON" else "المود: OFF"
            setTextColor(Color.WHITE)
            textSize = 15f
            setPadding(0, 0, 0, 12)
        }

        val onBtn = Button(this).apply {
            text = "ON"
            setOnClickListener {
                isModOn = true
                panelStatus?.text = "المود: ON"
                updateBubbleStyle()
                launchOxideBinary()
            }
        }

        val offBtn = Button(this).apply {
            text = "OFF (إغلاق)"
            setOnClickListener {
                isModOn = false
                stopOxideBinary()
                stopSelf()
            }
        }

        panel.addView(panelStatus)
        panel.addView(onBtn)
        panel.addView(offBtn)

        windowManager?.addView(panel, params)
        panelView = panel
    }

    private fun removePanel() {
        panelView?.let {
            if (it.windowToken != null) windowManager?.removeView(it)
        }
        panelView = null
        panelStatus = null
    }

    override fun onDestroy() {
        stopOxideBinary()
        removePanel()
        bubbleView?.let {
            if (it.windowToken != null) windowManager?.removeView(it)
        }
        bubbleView = null
        super.onDestroy()
    }
}

package com.eni.oxide.overlay

import android.content.Context
import java.io.DataOutputStream
import java.io.File
import java.io.FileOutputStream

object RootHelper {

    fun deployAndRun(
        context: Context,
        assetPath: String = "oxide/arm64-v8a/menu.sh"
    ): Boolean {
        val targetPath = "/data/local/tmp/oxide_menu"
        return try {
            val tempFile = File(context.cacheDir, "oxide_menu_tmp")
            context.assets.open(assetPath).use { input ->
                FileOutputStream(tempFile).use { output ->
                    input.copyTo(output)
                }
            }

            val cmd = """
                cp '${tempFile.absolutePath}' '$targetPath' &&
                chown 0:0 '$targetPath' &&
                chmod 755 '$targetPath' &&
                pkill -f '$targetPath' || true;
                nohup '$targetPath' >/data/local/tmp/oxide_imgui.log 2>&1 &
            """.trimIndent()

            runRootCommand(cmd)
        } catch (_: Exception) {
            false
        }
    }

    fun stopOverlay(): Boolean {
        return runRootCommand("pkill -f '/data/local/tmp/oxide_menu' || killall oxide_menu || true")
    }

    fun runRootCommand(command: String): Boolean {
        return try {
            val process = Runtime.getRuntime().exec("su")
            DataOutputStream(process.outputStream).use { os ->
                os.writeBytes("$command\n")
                os.writeBytes("exit\n")
                os.flush()
            }
            process.waitFor() == 0
        } catch (_: Exception) {
            false
        }
    }
}

package ca.mpreg.imagedecoder

import android.graphics.Bitmap
import androidx.test.ext.junit.runners.AndroidJUnit4
import java.io.ByteArrayOutputStream
import kotlin.random.Random
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class FrameLifetimeTest {
    private fun page(): ByteArray {
        val random = Random(23)
        val pixels = IntArray(256 * 256) { random.nextInt() or 0xff000000.toInt() }
        val bitmap = Bitmap.createBitmap(pixels, 256, 256, Bitmap.Config.ARGB_8888)
        return try {
            val data = ByteArrayOutputStream()
            assertTrue(bitmap.compress(Bitmap.CompressFormat.PNG, 100, data))
            data.toByteArray()
        } finally {
            bitmap.recycle()
        }
    }

    @Test
    fun closingDecoderExpiresBorrowedFrame() {
        val png = page()
        val prefix = png.inputStream(0, png.size / 2)
        val frame = ImageDecoder.open(prefix, complete = false).use { it.decodeNext() }
        frame.use {
            assertTrue(it.partial)
            // Only request the view. Even a broken decoder must never be read here.
            assertThrows(IllegalStateException::class.java) { it.image }
        }
    }

    @Test
    fun closingDecoderPreservesOwnedFrame() {
        val frame = ImageDecoder.open(page().inputStream()).use { it.decodeNext() }
        frame.use {
            assertTrue(!it.partial)
            assertEquals(256 * 256 * 4, it.image.remaining())
        }
    }
}

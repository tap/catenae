// Copyright 2026 Timothy Place
package grin.controller

import GrinWriter
import Mixer
import java.io.Closeable
import java.io.DataOutputStream
import java.io.EOFException
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.Socket
import java.net.SocketTimeoutException
import java.nio.ByteBuffer
import java.util.concurrent.atomic.AtomicBoolean

// A narrow reference peer for the six-command hardware acceptance trace.
// Reconstruct each expected reply and compare every octet, including padding.
private fun ByteBuffer.oscString(text: String): ByteBuffer {
    put(text.toByteArray(Charsets.US_ASCII))
    put(0.toByte())
    while (position() % 4 != 0) put(0.toByte())
    return this
}

private fun message(
    route: String, id: Int, path: String, value: Float? = null, revision: Int? = null
): ByteArray {
    val tags = when {
        revision != null -> ",isif"
        value != null -> ",isf"
        else -> ",is"
    }
    val data = ByteBuffer.allocate(128)
    data.oscString(route).oscString(tags).putInt(id).oscString(path)
    if (revision != null) data.putInt(revision)
    if (value != null) data.putFloat(value)
    return data.array().copyOf(data.position())
}

private const val TIMEOUT_MS = 5000

private class Exchange(private val socket: Socket) {
    private val input = socket.getInputStream()
    private val output = DataOutputStream(socket.getOutputStream())

    private fun exact(n: Int, start: Long): ByteArray {
        val data = ByteArray(n)
        var count = 0
        while (count < n) {
            val remaining = TIMEOUT_MS - (System.nanoTime() - start) / 1_000_000L
            if (remaining <= 0) throw SocketTimeoutException("Incomplete reply")
            socket.soTimeout = remaining.toInt()
            val got = input.read(data, count, n - count)
            if (got <= 0) throw EOFException("Disconnected during reply")
            count += got
        }
        return data
    }

    private fun request(wire: ByteArray): ByteArray {
        output.writeInt(wire.size)
        output.write(wire)
        output.flush()
        val start = System.nanoTime()
        val size = ByteBuffer.wrap(exact(4, start)).int
        check(size in 8..1024 && size % 4 == 0) { "Bad frame length" }
        return exact(size, start)
    }

    fun set(id: Int, path: String, value: Float, replay: Boolean): Int {
        val command = message("/grin/set", id, path, value)
        val receipt = request(command)
        val revision = ByteBuffer.wrap(receipt).getInt(receipt.size - 8)
        check(revision > 0 && receipt.contentEquals(
            message("/grin/accepted", id, path, value, revision)
        )) { "Invalid acceptance for $path" }
        if (replay) {
            check(request(command).contentEquals(receipt)) { "Changed replay for $path" }
        }
        return revision
    }

    fun verify(id: Int, path: String, expected: Float, revision: Int) {
        val reply = request(message("/grin/get", id, path))
        check(reply.contentEquals(message("/grin/value", id, path, expected, revision))) {
            "Unexpected snapshot for $path at revision $revision"
        }
    }
}

class Controller(private val port: Int = 9710) : Closeable {
    private val used = AtomicBoolean(false)
    private val closed = AtomicBoolean(false)
    @Volatile private var active: Socket? = null

    init {
        require(port in 1..65535)
    }

    private fun connection(block: (Exchange) -> Unit) {
        Socket().use { socket ->
            active = socket
            try {
                check(!closed.get()) { "Cancelled" }
                val address = InetAddress.getByAddress(byteArrayOf(127, 0, 0, 1))
                socket.connect(InetSocketAddress(address, port), TIMEOUT_MS)
                socket.tcpNoDelay = true
                block(Exchange(socket))
            } finally {
                active = null
            }
        }
    }

    // Run once on a worker. The UI thread can cancel outstanding I/O with close().
    fun run(): String {
        check(used.compareAndSet(false, true)) { "Controller already used" }
        var gainRevision = 0
        var panRevision = 0
        var gainPath = ""
        connection { link ->
            val writer = GrinWriter { path, value ->
                gainPath = path
                gainRevision = link.set(1, path, value, replay = true)
                link.verify(2, path, value, gainRevision)
                true
            }
            check(Mixer.set_channel_1_gain(writer, -6f))
        }
        connection { link ->
            link.verify(1, gainPath, -6f, gainRevision)
            val writer = GrinWriter { path, value ->
                panRevision = link.set(2, path, value, replay = false)
                link.verify(3, path, value, panRevision)
                true
            }
            check(Mixer.set_channel_1_pan(writer, 0.25f))
        }
        return "PASS gain=-6.0 revision=$gainRevision pan=0.25 revision=$panRevision"
    }

    override fun close() {
        closed.set(true)
        active?.close()
    }
}

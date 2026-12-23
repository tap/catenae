// Copyright 2026 Timothy Place
package grin.controller

fun main(args: Array<String>) {
    require(args.size <= 1) { "Expected an optional loopback port" }
    val port = args.firstOrNull()?.toInt() ?: 9710
    Controller(port).use { println(it.run()) }
}

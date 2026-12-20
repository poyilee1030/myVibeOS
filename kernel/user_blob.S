/* user_blob.S — 把使用者程式的平面二進位原封不動包進 kernel
 *   ring3.bin（Step 14 的組語小程式）。
 *   Step 15 的 hello.bin 也曾放在這裡；Step 17 起 hello 是檔案系統裡的 HELLO.ELF。 */
.section .rodata
.global ring3_start, ring3_end
ring3_start:
    .incbin "build/ring3.bin"
ring3_end:

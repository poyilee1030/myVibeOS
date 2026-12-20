/* user_blob.S — 把使用者程式的平面二進位原封不動包進 kernel
 *   ring3.bin（Step 14 的組語小程式）、hello.bin（Step 15 的 C 程式）*/
.section .rodata
.global ring3_start, ring3_end
ring3_start:
    .incbin "build/ring3.bin"
ring3_end:

.global hello_start, hello_end
hello_start:
    .incbin "build/hello.bin"
hello_end:

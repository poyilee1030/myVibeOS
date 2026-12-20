/* user_blob.S — 把 build/ring3.bin（user/ring3.S 連結成的平面二進位）原封不動包進 kernel（Step 14）*/
.section .rodata
.global ring3_start, ring3_end
ring3_start:
    .incbin "build/ring3.bin"
ring3_end:

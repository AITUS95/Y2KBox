; Bare-metal VMPort GuestRPC test for guestinfo.y2kbox.gpu_identity.
;
; Builds to a bootable 512-byte sector (`nasm -fbin`), switches to 32-bit
; protected mode, queries `info-get guestinfo.y2kbox.gpu_identity` over
; VMware RPCI (port 0x5658, cmd 30), and prints "OK\n" to isa-debugcon
; (0x402) only if the host replies "1 nvidia-6800gt".

[BITS 16]
[ORG 0x7C00]

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7B00
    lgdt [gdt_desc]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:pm32

[BITS 32]
pm32:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov esp, 0x7B00

    ; 1. RPCI OPEN (with cookie flag)
    mov ebx, 0xC9435052         ; 0x49435052 | 0x80000000
    mov ecx, 30                 ; OPEN (0 << 16) | 30
    mov dword [chan_dx], 0x5658
    call rpci_call
    test ecx, 0x00010000
    jz fail
    mov [chan_dx], edx
    and edi, 0xFFFF
    mov [cookie_lo], edi
    and esi, 0xFFFF
    mov [cookie_hi], esi

    ; 2. RPCI SENDSIZE
    mov ebx, req_len
    mov ecx, (1 << 16) | 30
    call rpci_call
    test ecx, 0x00010000
    jz fail

    ; 3. RPCI SENDPAYLOAD (4 bytes per call)
    mov ebp, req_str
.send_loop:
    cmp ebp, req_end
    jae .send_done
    mov ebx, [ebp]
    mov ecx, (2 << 16) | 30
    call rpci_call
    test ecx, 0x00010000
    jz fail
    add ebp, 4
    jmp .send_loop
.send_done:

    ; 4. RPCI RECVSIZE
    xor ebx, ebx
    mov ecx, (3 << 16) | 30
    call rpci_call
    and ecx, 0x00030000
    cmp ecx, 0x00030000         ; SUCCESS | DORECV
    jne fail
    cmp ebx, exp_len
    jne fail

    ; 5. RPCI RECVPAYLOAD into 0x8000
    mov ebp, 0x8000
.recv_loop:
    cmp ebp, 0x8000 + exp_len
    jae .recv_done
    mov ebx, 1
    mov ecx, (4 << 16) | 30
    call rpci_call
    test ecx, 0x00010000
    jz fail
    mov [ebp], ebx
    add ebp, 4
    jmp .recv_loop
.recv_done:

    ; 6. RPCI CLOSE
    xor ebx, ebx
    mov ecx, (6 << 16) | 30
    call rpci_call

    ; Verify reply == "1 nvidia-6800gt"
    mov esi, 0x8000
    mov edi, exp_str
    mov ecx, exp_len
    cld
    repe cmpsb
    jne fail

    mov dx, 0x402
    mov al, 'O'
    out dx, al
    mov al, 'K'
    out dx, al
    mov al, 10
    out dx, al
    mov dx, 0xF4
    xor eax, eax
    out dx, eax
    hlt

fail:
    mov dx, 0x402
    mov al, 'F'
    out dx, al
    mov al, 10
    out dx, al
    mov dx, 0xF4
    mov eax, 1
    out dx, eax
    hlt

rpci_call:
    mov eax, 0x564D5868
    mov edx, [chan_dx]
    mov esi, [cookie_hi]
    mov edi, [cookie_lo]
    in eax, dx
    ret

align 4
gdt:
    dq 0x0000000000000000
    dq 0x00CF9A000000FFFF       ; 0x08 code32
    dq 0x00CF92000000FFFF       ; 0x10 data32
gdt_desc:
    dw gdt_desc - gdt - 1
    dd gdt

req_str:
    db "info-get guestinfo.y2kbox.gpu_identity"
req_end:
req_len equ req_end - req_str
    db 0, 0, 0, 0               ; safe 4-byte tail read padding

exp_str:
    db "1 nvidia-6800gt"
exp_len equ $ - exp_str

chan_dx:   dd 0
cookie_lo: dd 0
cookie_hi: dd 0

times 510 - ($ - $$) db 0
dw 0xAA55

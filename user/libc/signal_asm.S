// A handler's return address: rsp is at the signal frame when it gets here
        .text
        .global __restore_rt
__restore_rt:
        mov $15, %rax           // rt_sigreturn
        syscall
        ud2                     // rt_sigreturn doesn't come back here

        .section .note.GNU-stack,"",@progbits

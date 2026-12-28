    .section .rodata
    .global scene_ram, scene_task
    .balign 32
scene_ram:  .incbin SCENE_RAM
    .balign 32
scene_task: .incbin SCENE_TASK

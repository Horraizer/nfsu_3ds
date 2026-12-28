.section .rodata
.balign 4
.global road_shader
road_shader:
.incbin "road.shbin"
.global road_shader_size
.balign 4
road_shader_size:
.word . - road_shader

.section .rodata
.balign 4
.global wet_shader
wet_shader:
.incbin "wet.shbin"
.global wet_shader_size
.balign 4
wet_shader_size:
.word . - wet_shader
.section .rodata
.balign 4
.global static_shader
static_shader:
.incbin "static.shbin"
.global static_shader_size
.balign 4
static_shader_size:
.word . - static_shader

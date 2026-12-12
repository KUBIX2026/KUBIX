# crt0_min.S: arranque minimo propio para la prueba del LED (camino B).
# Archivo NUEVO; no toca el crt0 del grupo.
#
# Solo pone la pila y salta a main. Este programa no tiene datos que
# copiar ni bss que limpiar, asi que no hace falta nada mas.

.section .text.start
.global _start
.type _start, @function
_start:
    la sp, _stack_top    # pila al tope de la RAM (del linker)
    call main
hang:
    j hang               # si main vuelve, se queda aqui

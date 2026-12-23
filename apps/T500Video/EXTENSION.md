# T500 Video desde una extensión de navegador

El reproductor ya admite órdenes de fuera. La extensión todavía no está hecha; esto es lo que puede usar.

## 1. Abrir un vídeo (sin instalar nada más en el navegador)
`5-instalar-reproductor.cmd` registra el enlace `t500video:`. Una extensión, o una página, abre:

    t500video:abrir?url=https%3A%2F%2Fsitio%2Fvideo.mp4&t=30&pantalla=1

| Dato | Qué es |
|---|---|
| `url` | Dirección `http` o `https` del vídeo, codificada con `encodeURIComponent` |
| `t` | Segundo por el que empezar (opcional) |
| `pantalla` | `1`: a pantalla completa (opcional) |

Solo se aceptan `http` y `https`: una página no puede abrir archivos de la tablet ni pasar otras opciones. El navegador pregunta la primera vez.

La dirección tiene que ser la del archivo de vídeo. Los sitios que mandan el vídeo a trozos desde JavaScript (YouTube, por ejemplo) no dan una dirección que sirva.

## 2. Dentro de la página, en el sitio del vídeo
Una extensión no puede ejecutar programas: hace falta un programa puente (*native messaging*), que reciba sus mensajes y llame a `T500Video.exe`. Si ya está abierto, las órdenes van a esa ventana:

    T500Video.exe "https://sitio/video.mp4" /lugar:x,y,ancho,alto     sin marco, encima de todo, en puntos de la pantalla
    T500Video.exe /lugar:x,y,ancho,alto                               al mover o desplazar la página
    T500Video.exe /pausa      /seguir      /ir:SEGUNDO      /velocidad:1.5      /cerrar

Un programa puente puede mandarlas sin arrancar otro proceso: `WM_COPYDATA` a la ventana de clase `T500Video`, con `dwData = 0x54355631` y la línea de órdenes completa en UTF-16 acabada en cero (la primera palabra se ignora).

## 3. Sin el reproductor
Cualquier programa puede usar la capa de vídeo directamente: `drivers/common/t500video.h`.

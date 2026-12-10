# Avisos de terceros

Este software utiliza componentes de terceros cuyos avisos se reproducen o referencian a continuación. Los textos completos de licencia deben acompañar a cualquier distribución binaria (ver `DEPENDENCY_LICENSES.md`).

## wxWidgets 3.3.4

- Proyecto: https://www.wxwidgets.org/
- Licencia: wxWindows Library Licence 3.1 (SPDX: `wxWindows`)
- Resumen de obligaciones: incluir el texto de la licencia y el aviso de copyright en las distribuciones; el uso en software propietario está permitido por la excepción de la licencia.
- Texto completo: `docs/licence.txt` en el código fuente de wxWidgets (https://github.com/wxWidgets/wxWidgets/blob/v3.3.4/docs/licence.txt).

## GoogleTest 1.18.0

- Proyecto: https://github.com/google/googletest
- Licencia: BSD-3-Clause
- Resumen de obligaciones: conservar el aviso de copyright y la cláusula de exención en cualquier redistribución del código de la herramienta de pruebas. Es una dependencia de desarrollo: no se distribuye en los binarios de la aplicación.

## Librerías incluidas y compiladas por wxWidgets

zlib, libpng, libjpeg (IJG), libtiff, expat, pcre2, sqlite3 y otras utilidades incluidas en el árbol de wxWidgets bajo sus licencias permisivas originales. El detalle se auditará con ScanCode Toolkit antes de la primera distribución.

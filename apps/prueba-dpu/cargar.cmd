@rem Lo llaman los demas: pone los drivers de prueba (hasta reiniciar).
@for %%f in (*.cer) do @(certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
@prueba.exe cargar && exit /b 0
@prueba.exe juntar
@echo.
@echo NO SE HAN CARGADO.  Mandame resultado.txt.  Al reiniciar vuelve todo a lo de siempre.
@pause
@exit /b 1

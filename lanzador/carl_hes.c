/*
 * CARL-HES: lanzador del aplicativo para Windows.
 *
 * 1. Si existe la carpeta "mysql" junto al ejecutable, inicia ese MySQL portable en un
 *    puerto libre (3307 en adelante); la primera vez crea la base hes_spcc con el script.
 * 2. Busca PHP: carpeta "php" junto al ejecutable, XAMPP o la variable PATH.
 * 3. Inicia el servidor web de PHP, oculto, en un puerto libre de 127.0.0.1.
 * 4. Abre el aplicativo en una ventana propia de Microsoft Edge o Google Chrome
 *    (modo aplicación, sin barra de direcciones).
 * 5. Al cerrar la ventana, detiene PHP y apaga MySQL de forma ordenada.
 *
 * Proyecto académico del curso Gestión de Datos e Información (UCSM, 2026), Grupo 08.
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>

#define TITULO L"CARL-HES"
#define RUTA 1024

static wchar_t carpeta[RUTA];
static wchar_t datos[RUTA];
static HANDLE trabajo;

/* Aviso visible mientras se inician la base de datos y el servidor. */
static HWND aviso;
static DWORD hilo_aviso_id;
static HANDLE hilo_aviso;

static DWORD WINAPI hilo_del_aviso(LPVOID texto)
{
    int ancho = 460, alto = 120;
    int x = (GetSystemMetrics(SM_CXSCREEN) - ancho) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - alto) / 2;
    aviso = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"STATIC", (const wchar_t *) texto,
                            WS_POPUP | WS_BORDER | WS_VISIBLE | SS_CENTER, x, y, ancho, alto, NULL, NULL, NULL, NULL);
    HFONT fuente = CreateFontW(-18, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SendMessageW(aviso, WM_SETFONT, (WPARAM) fuente, TRUE);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (aviso) {
        DestroyWindow(aviso);
    }
    DeleteObject(fuente);
    return 0;
}

static void mostrar_aviso(const wchar_t *texto)
{
    static wchar_t copia[512];
    if (hilo_aviso) {
        if (aviso) {
            SetWindowTextW(aviso, texto);
        }
        return;
    }
    wcsncpy(copia, texto, 511);
    hilo_aviso = CreateThread(NULL, 0, hilo_del_aviso, copia, 0, &hilo_aviso_id);
    for (int i = 0; i < 50 && !aviso; i++) {
        Sleep(20);
    }
}

static void cerrar_aviso(void)
{
    if (hilo_aviso) {
        PostThreadMessageW(hilo_aviso_id, WM_QUIT, 0, 0);
        WaitForSingleObject(hilo_aviso, 2000);
        CloseHandle(hilo_aviso);
        hilo_aviso = NULL;
        aviso = NULL;
    }
}

static void mensaje(UINT tipo, const wchar_t *formato, ...)
{
    cerrar_aviso();
    wchar_t texto[4096];
    va_list args;
    va_start(args, formato);
    _vsnwprintf(texto, 4095, formato, args);
    va_end(args);
    texto[4095] = 0;
    MessageBoxW(NULL, texto, TITULO, MB_OK | MB_SETFOREGROUND | tipo);
}

static BOOL existe(const wchar_t *ruta)
{
    DWORD a = GetFileAttributesW(ruta);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void quitar_nombre(wchar_t *ruta)
{
    wchar_t *barra = wcsrchr(ruta, L'\\');
    if (barra) {
        *barra = 0;
    }
}

static BOOL buscar_php(wchar_t *php)
{
    const wchar_t *xampp[] = {L"C:\\xampp\\php\\php.exe", L"D:\\xampp\\php\\php.exe"};
    _snwprintf(php, RUTA, L"%ls\\php\\php.exe", carpeta);
    if (existe(php)) {
        return TRUE;
    }
    for (int i = 0; i < 2; i++) {
        if (existe(xampp[i])) {
            wcscpy(php, xampp[i]);
            return TRUE;
        }
    }
    return SearchPathW(NULL, L"php.exe", NULL, RUTA, php, NULL) > 0;
}

static BOOL buscar_navegador(wchar_t *navegador)
{
    const wchar_t *variables[] = {L"ProgramFiles(x86)", L"ProgramFiles", L"LocalAppData"};
    const wchar_t *programas[] = {L"Microsoft\\Edge\\Application\\msedge.exe",
                                  L"Google\\Chrome\\Application\\chrome.exe"};
    wchar_t base[RUTA];
    for (int p = 0; p < 2; p++) {
        for (int v = 0; v < 3; v++) {
            if (GetEnvironmentVariableW(variables[v], base, RUTA) > 0) {
                _snwprintf(navegador, RUTA, L"%ls\\%ls", base, programas[p]);
                if (existe(navegador)) {
                    return TRUE;
                }
            }
        }
    }
    return FALSE;
}

/* Intenta conectarse a 127.0.0.1:puerto con un tiempo máximo en milisegundos. */
static BOOL hay_servicio(int puerto, int espera)
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        return FALSE;
    }
    u_long sin_bloqueo = 1;
    ioctlsocket(s, FIONBIO, &sin_bloqueo);
    struct sockaddr_in destino = {0};
    destino.sin_family = AF_INET;
    destino.sin_port = htons((u_short) puerto);
    destino.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    connect(s, (struct sockaddr *) &destino, sizeof destino);
    fd_set escritura, error;
    FD_ZERO(&escritura);
    FD_ZERO(&error);
    FD_SET(s, &escritura);
    FD_SET(s, &error);
    struct timeval tiempo = {espera / 1000, (espera % 1000) * 1000};
    BOOL conectado = select(0, NULL, &escritura, &error, &tiempo) > 0 && FD_ISSET(s, &escritura);
    closesocket(s);
    return conectado;
}

static BOOL puerto_libre(int puerto)
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        return FALSE;
    }
    struct sockaddr_in direccion = {0};
    direccion.sin_family = AF_INET;
    direccion.sin_port = htons((u_short) puerto);
    direccion.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    BOOL libre = bind(s, (struct sockaddr *) &direccion, sizeof direccion) == 0;
    closesocket(s);
    return libre && !hay_servicio(puerto, 150);
}

typedef struct {
    DWORD proceso;
    BOOL hallada;
} Busqueda;

/* Ventana visible del navegador lanzado (clase Chrome_WidgetWin_ con título). */
static BOOL CALLBACK revisar_ventana(HWND ventana, LPARAM parametro)
{
    Busqueda *b = (Busqueda *) parametro;
    DWORD proceso = 0;
    GetWindowThreadProcessId(ventana, &proceso);
    if (proceso == b->proceso && IsWindowVisible(ventana)) {
        wchar_t clase[64], titulo[256];
        GetClassNameW(ventana, clase, 64);
        if (wcsncmp(clase, L"Chrome_WidgetWin_", 17) == 0 && GetWindowTextW(ventana, titulo, 256) > 0) {
            b->hallada = TRUE;
            return FALSE;
        }
    }
    return TRUE;
}

/* Perfil propio del navegador sin modo en segundo plano, para que se cierre con su ventana. */
static void preparar_perfil(const wchar_t *perfil)
{
    wchar_t estado[RUTA];
    _snwprintf(estado, RUTA, L"%ls\\Local State", perfil);
    if (existe(estado)) {
        return;
    }
    HANDLE f = CreateFileW(estado, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        const char *contenido = "{\"background_mode\":{\"enabled\":false}}";
        DWORD escritos;
        WriteFile(f, contenido, (DWORD) strlen(contenido), &escritos, NULL);
        CloseHandle(f);
    }
}

static BOOL iniciar_con(wchar_t *linea, HANDLE entrada, HANDLE salida, BOOL oculto, PROCESS_INFORMATION *pi)
{
    STARTUPINFOW si = {0};
    si.cb = sizeof si;
    if (salida) {
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = entrada ? entrada : GetStdHandle(STD_INPUT_HANDLE);
        si.hStdOutput = salida;
        si.hStdError = salida;
    }
    return CreateProcessW(NULL, linea, NULL, NULL, salida != NULL,
                          oculto ? CREATE_NO_WINDOW | CREATE_SUSPENDED : 0, NULL, carpeta, &si, pi);
}

static BOOL iniciar(wchar_t *linea, HANDLE salida, BOOL oculto, PROCESS_INFORMATION *pi)
{
    return iniciar_con(linea, NULL, salida, oculto, pi);
}

static HANDLE abrir_registro(const wchar_t *ruta, BOOL anexar)
{
    SECURITY_ATTRIBUTES heredable = {sizeof heredable, NULL, TRUE};
    HANDLE h = CreateFileW(ruta, anexar ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           &heredable, anexar ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    return h == INVALID_HANDLE_VALUE ? NULL : h;
}

/* Ejecuta un programa oculto y espera su fin; devuelve el código de salida o -1. */
static long ejecutar(wchar_t *linea, HANDLE entrada, HANDLE salida, DWORD espera)
{
    PROCESS_INFORMATION pi;
    if (!iniciar_con(linea, entrada, salida, TRUE, &pi)) {
        return -1;
    }
    AssignProcessToJobObject(trabajo, pi.hProcess);
    ResumeThread(pi.hThread);
    DWORD r = WaitForSingleObject(pi.hProcess, espera);
    DWORD codigo = (DWORD) -1;
    if (r == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &codigo);
    } else {
        TerminateProcess(pi.hProcess, 1);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return r == WAIT_OBJECT_0 ? (long) codigo : -1;
}

/* ---------------------------------------------------------------- MySQL portable */
static wchar_t base_mysql[RUTA], mysqld[RUTA], cliente_mysql[RUTA], datos_bd[RUTA], registro_bd[RUTA];
static int puerto_bd = 3306;
static BOOL bd_propia = FALSE;
static PROCESS_INFORMATION servidor_bd;

static BOOL existe_carpeta(const wchar_t *ruta)
{
    DWORD a = GetFileAttributesW(ruta);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

/* Convierte una ruta existente a su forma corta (8.3) para evitar tildes o eñes en las rutas que recibe MySQL. */
static void ruta_corta(wchar_t *ruta)
{
    wchar_t corta[RUTA];
    DWORD n = GetShortPathNameW(ruta, corta, RUTA);
    if (n > 0 && n < RUTA) {
        wcscpy(ruta, corta);
    }
}

/* 0: no hay MySQL portable; 1: iniciado; -1: error (ya se mostró el mensaje). */
static int iniciar_mysql(void)
{
    _snwprintf(base_mysql, RUTA, L"%ls\\mysql", carpeta);
    _snwprintf(mysqld, RUTA, L"%ls\\bin\\mysqld.exe", base_mysql);
    _snwprintf(cliente_mysql, RUTA, L"%ls\\bin\\mysql.exe", base_mysql);
    _snwprintf(registro_bd, RUTA, L"%ls\\mysql.log", datos);
    if (!existe(mysqld)) {
        return 0;
    }
    /* Los datos van en %LOCALAPPDATA%\CARL-HES, que siempre se puede escribir. */
    wchar_t carpeta_datos[RUTA];
    wcscpy(carpeta_datos, datos);
    ruta_corta(carpeta_datos);
    _snwprintf(datos_bd, RUTA, L"%ls\\mysql_data", carpeta_datos);
    ruta_corta(base_mysql);

    puerto_bd = 0;
    for (int p = 3307; p <= 3330 && !puerto_bd; p++) {
        if (puerto_libre(p)) {
            puerto_bd = p;
        }
    }
    if (!puerto_bd) {
        mensaje(MB_ICONERROR, L"Los puertos 3307 a 3330 están ocupados; no se pudo iniciar la base de datos.");
        return -1;
    }

    wchar_t marca[RUTA];
    _snwprintf(marca, RUTA, L"%ls\\carl_hes_lista.txt", datos_bd);
    BOOL nueva = !existe(marca);
    BOOL cargar = nueva;
    if (nueva) {
        mostrar_aviso(L"\nPreparando la base de datos de CARL-HES...\n\nSolo la primera vez: tarda alrededor de un minuto.");
    }
    HANDLE log = abrir_registro(registro_bd, FALSE);
    static wchar_t linea[8192];

    if (nueva) {
        if (existe_carpeta(datos_bd)) {
            wchar_t viejo[RUTA];
            _snwprintf(viejo, RUTA, L"%ls_incompleta_%lu", datos_bd, GetTickCount());
            MoveFileW(datos_bd, viejo);
        }
        _snwprintf(linea, 8191,
                   L"\"%ls\" --no-defaults --initialize-insecure --basedir=\"%ls\" --datadir=\"%ls\""
                   L" --lower-case-table-names=1 --console",
                   mysqld, base_mysql, datos_bd);
        if (ejecutar(linea, NULL, log, 180000) != 0) {
            mensaje(MB_ICONERROR, L"No se pudo preparar la base de datos.\n\nRevise el archivo:\n%ls", registro_bd);
            return -1;
        }
    }

    _snwprintf(linea, 8191,
               L"\"%ls\" --no-defaults --basedir=\"%ls\" --datadir=\"%ls\" --port=%d --bind-address=127.0.0.1"
               L" --mysqlx=OFF --skip-log-bin --lower-case-table-names=1 --innodb-redo-log-capacity=16M"
               L" --character-set-server=utf8mb4 --collation-server=utf8mb4_0900_ai_ci --console",
               mysqld, base_mysql, datos_bd, puerto_bd);
    if (!iniciar(linea, log ? log : NULL, TRUE, &servidor_bd)) {
        mensaje(MB_ICONERROR, L"No se pudo iniciar MySQL (error %lu):\n%ls", GetLastError(), mysqld);
        return -1;
    }
    AssignProcessToJobObject(trabajo, servidor_bd.hProcess);
    ResumeThread(servidor_bd.hThread);
    bd_propia = TRUE;

    BOOL listo = FALSE;
    for (int i = 0; i < 600 && !listo; i++) {
        if (WaitForSingleObject(servidor_bd.hProcess, 0) == WAIT_OBJECT_0) {
            DWORD codigo = 0;
            GetExitCodeProcess(servidor_bd.hProcess, &codigo);
            if (codigo == 0xC0000135) {
                mensaje(MB_ICONERROR, L"MySQL no pudo iniciarse porque falta un componente de Windows.\n\n"
                                      L"Instale «Microsoft Visual C++ Redistributable 2015-2022 (x64)» y vuelva a abrir CARL-HES.");
            } else {
                mensaje(MB_ICONERROR, L"MySQL se detuvo al iniciar (código %lu).\n\nRevise el archivo:\n%ls", codigo, registro_bd);
            }
            bd_propia = FALSE;
            return -1;
        }
        listo = hay_servicio(puerto_bd, 100);
        if (!listo) {
            Sleep(100);
        }
    }
    if (!listo) {
        mensaje(MB_ICONERROR, L"MySQL no respondió en el puerto %d.\n\nRevise el archivo:\n%ls", puerto_bd, registro_bd);
        return -1;
    }

    /* Si la base ya existía, comprueba que el usuario app_hes pueda entrar; si no, la vuelve a cargar. */
    if (!cargar) {
        _snwprintf(linea, 8191,
                   L"\"%ls\" --no-defaults -u app_hes --password=HesApp2026# --host=127.0.0.1 --port=%d"
                   L" -e \"SELECT 1\" hes_spcc", cliente_mysql, puerto_bd);
        if (ejecutar(linea, NULL, log, 30000) != 0) {
            cargar = TRUE;
            mostrar_aviso(L"\nPreparando la base de datos de CARL-HES...\n\nTarda alrededor de un minuto.");
        }
    }

    if (cargar) {
        wchar_t script[RUTA];
        _snwprintf(script, RUTA, L"%ls\\CARL-HES_base_de_datos.sql", base_mysql);
        SECURITY_ATTRIBUTES heredable = {sizeof heredable, NULL, TRUE};
        HANDLE entrada = CreateFileW(script, GENERIC_READ, FILE_SHARE_READ, &heredable, OPEN_EXISTING,
                                     FILE_ATTRIBUTE_NORMAL, NULL);
        if (entrada == INVALID_HANDLE_VALUE) {
            mensaje(MB_ICONERROR, L"No se encontró el script de la base de datos:\n%ls", script);
            return -1;
        }
        _snwprintf(linea, 8191,
                   L"\"%ls\" --no-defaults -u root --host=127.0.0.1 --port=%d --default-character-set=utf8mb4",
                   cliente_mysql, puerto_bd);
        long r = ejecutar(linea, entrada, log, 300000);
        CloseHandle(entrada);
        if (r != 0) {
            mensaje(MB_ICONERROR, L"No se pudo cargar la base de datos hes_spcc (código %ld).\n\nRevise el archivo:\n%ls",
                    r, registro_bd);
            return -1;
        }
        HANDLE f = CreateFileW(marca, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD escritos;
            WriteFile(f, "ok", 2, &escritos, NULL);
            CloseHandle(f);
        }
    }

    wchar_t texto[16];
    _snwprintf(texto, 15, L"%d", puerto_bd);
    SetEnvironmentVariableW(L"CARL_HES_DB_PUERTO", texto);
    wchar_t archivo[RUTA];
    _snwprintf(archivo, RUTA, L"%ls\\puerto_bd.txt", datos);
    HANDLE f = CreateFileW(archivo, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        char numero[16];
        int n = snprintf(numero, sizeof numero, "%d", puerto_bd);
        DWORD escritos;
        WriteFile(f, numero, (DWORD) n, &escritos, NULL);
        CloseHandle(f);
    }
    return 1;
}

static void apagar_mysql(void)
{
    if (!bd_propia) {
        return;
    }
    wchar_t archivo[RUTA];
    _snwprintf(archivo, RUTA, L"%ls\\puerto_bd.txt", datos);
    DeleteFileW(archivo);
    static wchar_t linea[2048];
    _snwprintf(linea, 2047, L"\"%ls\" --no-defaults -u root --host=127.0.0.1 --port=%d -e \"SHUTDOWN\"",
               cliente_mysql, puerto_bd);
    HANDLE log = abrir_registro(registro_bd, TRUE);
    ejecutar(linea, NULL, log, 20000);
    WaitForSingleObject(servidor_bd.hProcess, 30000);
    if (log) {
        CloseHandle(log);
    }
}

int WINAPI wWinMain(HINSTANCE instancia, HINSTANCE anterior, PWSTR argumentos, int mostrar)
{
    (void) instancia; (void) anterior; (void) mostrar;
    BOOL modo_navegador = argumentos && wcsstr(argumentos, L"--navegador") != NULL;

    HANDLE unico = CreateMutexW(NULL, TRUE, L"Local\\CARL-HES");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        mensaje(MB_ICONINFORMATION, L"CARL-HES ya está abierto.\n\nBusque su ventana en la barra de tareas.");
        return 0;
    }

    GetModuleFileNameW(NULL, carpeta, RUTA);
    quitar_nombre(carpeta);

    wchar_t aplicativo[RUTA];
    _snwprintf(aplicativo, RUTA, L"%ls\\aplicativo", carpeta);
    wchar_t indice[RUTA];
    _snwprintf(indice, RUTA, L"%ls\\index.php", aplicativo);
    if (!existe(indice) && (wcsstr(carpeta, L"\\Temp\\") || wcsstr(carpeta, L".zip"))) {
        mensaje(MB_ICONERROR, L"CARL-HES se abrió desde dentro del archivo .zip.\n\n"
                              L"Primero descomprima el .zip (clic derecho > Extraer todo) y abra CARL-HES desde la carpeta extraída.");
        return 1;
    }
    if (!existe(indice)) {
        mensaje(MB_ICONERROR, L"No se encontró la carpeta «aplicativo» junto a CARL-HES.exe.\n\n"
                              L"Copie la carpeta completa de CARL-HES, sin mover sus archivos.");
        return 1;
    }

    wchar_t php[RUTA];
    if (!buscar_php(php)) {
        mensaje(MB_ICONERROR, L"No se encontró PHP.\n\n"
                              L"CARL-HES busca PHP en este orden:\n"
                              L"  1. La carpeta «php» junto a CARL-HES.exe.\n"
                              L"  2. XAMPP (C:\\xampp\\php\\php.exe).\n"
                              L"  3. La variable PATH de Windows.\n\n"
                              L"Instale XAMPP o ejecute «Preparar PHP portable.bat» en una computadora que tenga XAMPP.");
        return 1;
    }
    wchar_t carpeta_php[RUTA];
    wcscpy(carpeta_php, php);
    quitar_nombre(carpeta_php);
    wchar_t mysqli[RUTA];
    _snwprintf(mysqli, RUTA, L"%ls\\ext\\php_mysqli.dll", carpeta_php);
    if (!existe(mysqli)) {
        mensaje(MB_ICONERROR, L"El PHP encontrado no tiene la extensión mysqli:\n%ls\n\n"
                              L"Falta el archivo ext\\php_mysqli.dll.", php);
        return 1;
    }

    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);

    int puerto = 0;
    for (int p = 8080; p <= 8099 && !puerto; p++) {
        if (puerto_libre(p)) {
            puerto = p;
        }
    }
    if (!puerto) {
        mensaje(MB_ICONERROR, L"Los puertos 8080 a 8099 están ocupados. Cierre otros servidores web e intente de nuevo.");
        return 1;
    }

    wchar_t base[RUTA];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, base))) {
        GetTempPathW(RUTA, base);
    }
    _snwprintf(datos, RUTA, L"%ls\\CARL-HES", base);
    CreateDirectoryW(datos, NULL);
    wchar_t sesiones[RUTA], perfil[RUTA], registro[RUTA], errores[RUTA];
    _snwprintf(sesiones, RUTA, L"%ls\\sesiones", datos);
    _snwprintf(perfil, RUTA, L"%ls\\navegador", datos);
    _snwprintf(registro, RUTA, L"%ls\\servidor.log", datos);
    _snwprintf(errores, RUTA, L"%ls\\php_errores.log", datos);
    CreateDirectoryW(sesiones, NULL);
    CreateDirectoryW(perfil, NULL);

    trabajo = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limite = {0};
    limite.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(trabajo, JobObjectExtendedLimitInformation, &limite, sizeof limite);

    mostrar_aviso(L"\n\nAbriendo CARL-HES...");
    if (iniciar_mysql() < 0) {
        return 1;
    }

    HANDLE salida = abrir_registro(registro, FALSE);

    static wchar_t linea[8192];
    _snwprintf(linea, 8191,
               L"\"%ls\" -n -d \"extension_dir=\\\"%ls\\ext\\\"\" -d extension=mysqli"
               L" -d output_buffering=4096 -d default_charset=UTF-8 -d date.timezone=America/Lima"
               L" -d display_errors=0 -d log_errors=1 -d \"error_log=\\\"%ls\\\"\""
               L" -d \"session.save_path=\\\"%ls\\\"\" -S 127.0.0.1:%d -t \"%ls\"",
               php, carpeta_php, errores, sesiones, puerto, aplicativo);
    PROCESS_INFORMATION servidor;
    if (!iniciar(linea, salida, TRUE, &servidor)) {
        mensaje(MB_ICONERROR, L"No se pudo iniciar PHP (error %lu):\n%ls", GetLastError(), php);
        return 1;
    }
    AssignProcessToJobObject(trabajo, servidor.hProcess);
    ResumeThread(servidor.hThread);

    BOOL listo = FALSE;
    for (int i = 0; i < 100 && !listo; i++) {
        if (WaitForSingleObject(servidor.hProcess, 0) == WAIT_OBJECT_0) {
            DWORD codigo = 0;
            GetExitCodeProcess(servidor.hProcess, &codigo);
            if (codigo == 0xC0000135) {
                mensaje(MB_ICONERROR, L"PHP no pudo iniciarse porque falta un componente de Windows.\n\n"
                                      L"Instale «Microsoft Visual C++ Redistributable 2015-2022 (x64)» y vuelva a abrir CARL-HES.");
            } else {
                mensaje(MB_ICONERROR, L"El servidor de PHP se detuvo al iniciar (código %lu).\n\nRevise el archivo:\n%ls",
                        codigo, registro);
            }
            return 1;
        }
        listo = hay_servicio(puerto, 100);
        if (!listo) {
            Sleep(100);
        }
    }
    if (!listo) {
        mensaje(MB_ICONERROR, L"El servidor de PHP no respondió en el puerto %d.\n\nRevise el archivo:\n%ls", puerto, registro);
        return 1;
    }

    const wchar_t *pagina = L"index.php";
    if (!bd_propia && !hay_servicio(3306, 600)) {
        pagina = L"conexion.php";
        mensaje(MB_ICONWARNING, L"No se detectó MySQL en el puerto 3306.\n\n"
                                L"Inicie el servicio MySQL80 (Servicios de Windows) o instale MySQL Server 8.0 y la base de datos "
                                L"con «Instalar base de datos.bat».\n\n"
                                L"CARL-HES se abrirá en la página «Prueba de conexión».");
    }
    wchar_t direccion[256];
    _snwprintf(direccion, 255, L"http://127.0.0.1:%d/%ls", puerto, pagina);

    wchar_t navegador[RUTA];
    BOOL abierta = FALSE;
    BOOL ventana_propia = FALSE;
    cerrar_aviso();
    if (!modo_navegador && buscar_navegador(navegador)) {
        preparar_perfil(perfil);
        _snwprintf(linea, 8191,
                   L"\"%ls\" --app=%ls --user-data-dir=\"%ls\" --start-maximized --no-first-run"
                   L" --no-default-browser-check --disable-sync --hide-crash-restore-bubble"
                   L" --disable-features=Translate",
                   navegador, direccion, perfil);
        PROCESS_INFORMATION ventana;
        if (iniciar(linea, NULL, FALSE, &ventana)) {
            abierta = TRUE;
            DWORD inicio = GetTickCount();
            BOOL vista = FALSE;
            int ausente = 0;
            while (WaitForSingleObject(ventana.hProcess, 1000) == WAIT_TIMEOUT) {
                Busqueda b = {ventana.dwProcessId, FALSE};
                EnumWindows(revisar_ventana, (LPARAM) &b);
                if (b.hallada) {
                    vista = TRUE;
                    ausente = 0;
                } else if (vista && ++ausente >= 5) {
                    TerminateProcess(ventana.hProcess, 0);
                    break;
                }
            }
            ventana_propia = vista || GetTickCount() - inicio > 4000;
            CloseHandle(ventana.hThread);
            CloseHandle(ventana.hProcess);
        }
    }
    if (!abierta) {
        ShellExecuteW(NULL, L"open", direccion, NULL, NULL, SW_SHOWNORMAL);
    }
    if (!ventana_propia) {
        mensaje(MB_ICONINFORMATION, L"CARL-HES está abierto en su navegador:\n%ls\n\n"
                                    L"Cuando termine de usar el aplicativo, presione Aceptar para detener el servidor.", direccion);
    }

    TerminateProcess(servidor.hProcess, 0);
    apagar_mysql();
    TerminateJobObject(trabajo, 0);
    CloseHandle(trabajo);
    if (salida) {
        CloseHandle(salida);
    }
    WSACleanup();
    ReleaseMutex(unico);
    return 0;
}

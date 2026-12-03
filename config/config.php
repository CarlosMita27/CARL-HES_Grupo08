<?php
/**
 * Datos de conexión con la base de datos hes_spcc.
 *
 * El aplicativo usa el usuario app_hes, que solo tiene permiso para
 * ejecutar procedimientos almacenados (lo crea el script 05).
 * El lanzador CARL-HES.exe indica el puerto del MySQL portable en
 * la variable de entorno CARL_HES_DB_PUERTO; si no existe, se usa 3306.
 */
$puerto = getenv('CARL_HES_DB_PUERTO');
if (!$puerto && getenv('LOCALAPPDATA')) {
    $archivo = getenv('LOCALAPPDATA') . '\\CARL-HES\\puerto_bd.txt';
    if (is_file($archivo)) {
        $puerto = trim((string) file_get_contents($archivo));
    }
}

return [
    'servidor' => '127.0.0.1',
    'puerto'   => (int) ($puerto ?: 3306),
    'base'     => 'hes_spcc',
    'usuario'  => 'app_hes',
    'clave'    => 'HesApp2026#',
];

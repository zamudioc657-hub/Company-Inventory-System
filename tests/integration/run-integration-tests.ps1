# Starts a temporary MariaDB server in an empty data directory, applies every
# migration, runs integration_tests against it, then removes the server.
# An installed MariaDB service and its databases are never touched.
#
#   .\tests\integration\run-integration-tests.ps1
#   .\tests\integration\run-integration-tests.ps1 -MariaDbDir "D:\mariadb"
param(
    [string]$MariaDbDir,
    [string]$TestExe
)

$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)

if (-not $MariaDbDir) {
    $MariaDbDir = Get-ChildItem "$env:ProgramFiles\MariaDB *" -Directory |
        Sort-Object Name -Descending |
        Select-Object -First 1 -ExpandProperty FullName
}
if (-not $MariaDbDir) { throw 'MariaDB Server not found; pass -MariaDbDir.' }
$bin = Join-Path $MariaDbDir 'bin'
if (-not $TestExe) {
    $TestExe = Join-Path $root 'build\tests\Release\integration_tests.exe'
}
if (-not (Test-Path $TestExe)) {
    throw "Build the integration_tests target first: $TestExe not found."
}

# A free port chosen by the operating system.
$listener = [System.Net.Sockets.TcpListener]::new(
    [System.Net.IPAddress]::Loopback, 0)
$listener.Start()
$port = $listener.LocalEndpoint.Port
$listener.Stop()

$work = Join-Path ([IO.Path]::GetTempPath()) "inventory-it-$([guid]::NewGuid().ToString('N'))"
$data = Join-Path $work 'data'
$password = [guid]::NewGuid().ToString('N')
$server = $null
$exitCode = 1

New-Item -ItemType Directory -Path $work | Out-Null
try {
    & "$bin\mariadb-install-db.exe" "--datadir=$data" "--password=$password" |
        Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Could not create the test database.' }

    $server = Start-Process "$bin\mariadbd.exe" -PassThru -WindowStyle Hidden `
        -ArgumentList "--defaults-file=`"$data\my.ini`"", "--port=$port",
            '--bind-address=127.0.0.1', '--console' `
        -RedirectStandardError (Join-Path $work 'server.log')

    $env:MYSQL_PWD = $password
    $client = @('--no-defaults', '--protocol=tcp', '--host=127.0.0.1',
                "--port=$port", '--user=root', '--skip-ssl')

    $ready = $false
    $ErrorActionPreference = 'Continue'
    for ($attempt = 0; $attempt -lt 60 -and -not $ready; $attempt++) {
        Start-Sleep -Milliseconds 500
        & "$bin\mariadb-admin.exe" @client ping 2>$null | Out-Null
        $ready = $LASTEXITCODE -eq 0
    }
    $ErrorActionPreference = 'Stop'
    if (-not $ready) {
        Get-Content (Join-Path $work 'server.log') -Tail 30
        throw 'The test MariaDB server did not start.'
    }

    Get-ChildItem (Join-Path $root 'database\migrations\*.sql') |
        Sort-Object Name | ForEach-Object {
            $path = $_.FullName -replace '\\', '/'
            & "$bin\mariadb.exe" @client "--execute=source $path" | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "Migration failed: $($_.Name)" }
        }
    & "$bin\mariadb.exe" @client `
        '--execute=CREATE TABLE inventory_db.integration_test_database (id INT)'
    if ($LASTEXITCODE -ne 0) { throw 'Could not mark the test database.' }

    $env:INVENTORY_TEST_DB_PORT = "$port"
    $env:INVENTORY_TEST_DB_USER = 'root'
    $env:INVENTORY_TEST_DB_PASSWORD = $password
    & $TestExe
    $exitCode = $LASTEXITCODE
}
finally {
    Remove-Item Env:MYSQL_PWD, Env:INVENTORY_TEST_DB_PORT,
        Env:INVENTORY_TEST_DB_USER, Env:INVENTORY_TEST_DB_PASSWORD `
        -ErrorAction SilentlyContinue
    if ($server -and -not $server.HasExited) {
        Stop-Process -Id $server.Id -Force
        $server.WaitForExit()
    }
    Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}
exit $exitCode

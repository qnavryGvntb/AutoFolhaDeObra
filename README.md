# AutoFolhaDeObra

## Inicializar e correr

### Requisitos
- CMake 3.20 ou superior;
- Compilador C++17;
- SQLite3 e respetivos ficheiros de desenvolvimento;
- Acesso à Internet durante a configuração do CMake, para fetch de cpp-httplib e nlohmann/json;

### 1. Compilar
Executar na Powershell:
```powershell
cd .\server
cmake -S . -B build
cmake --build build --config Release
```
> Todo o processo de inicialização do servidor é feito a partir do diretóio `server` e assume que o utilizador não sai deste diretório

Deve criar dois executáveis:
- `.\build\Release\server.exe` servidor HTTP;
- `.\build\Release\setup.exe` inicializador e verificador do esquema SQLite;

> **Nota:** os executáveis podem estar também em `.\build\server.exe` e `.\build\setup.exe`

### 2. Inicializar
Antes da primeira execução, inicializar a base de dados com:
```powershell
.\build\Release\setup.exe
```

Por omissão, a base de dados é inicializada em `data\app.db`, é possível indicar outro caminho com:
```powershell
.\build\Release\setup.exe "PATH"
```

### 3. Correr o servidor
```powershell
.\build\Release\server.exe
```

Por omissão, o servidor escuta em `http://127.0.0.1:8080` e usa `data\app.db`, é possível configurar com:
```powershell
$env:HOST = "127.0.0.1"
$env:PORT = "8080"
$env:DATABASE_PATH = "data\app.db"
.\build\Release\server.exe
```

### 4. Parar o Servidor
- Ctrl + C

ou

- Ao correr o servidor, deve aparecer uma mensagem `PID: 12345`. Executar:
    ```powershell
    kill 12345
    ```

> Substituir 12345 pelo PID correto

## API
Consultar [`server/API.txt`](server/API.txt) para a lista completa de rotas, campos JSON e operações.

## Base de Dados
Consultar o schema em [`server/SCHEMA.txt`](server/SCHEMA.txt)

FIFA 15 — Build Environment

Ambiente de compilação

O projeto utilizará compilação Linux na nuvem.

Ferramentas planejadas

- Git
- CMake
- Ninja
- Clang
- Python 3.10+
- Android NDK 28.x
- Android SDK
- JDK 17
- Gradle

Arquitetura de destino

- Android ARM64
- ABI: arm64-v8a

Automação

GitHub Actions será utilizado para:

- Configurar o ambiente Linux.
- Instalar as dependências.
- Compilar os componentes nativos.
- Gerar APK experimental.
- Armazenar os resultados da compilação.

Entrada da recompilação

O projeto precisará de uma cópia própria e legítima dos arquivos do FIFA 15 Xbox 360.

Os arquivos originais do jogo não devem ser enviados ao repositório público.

Observação

A configuração definitiva depende da análise das dependências e da adaptação da base PES 2018.

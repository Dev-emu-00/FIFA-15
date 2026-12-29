Análise da Base PES 2018 — Projeto FIFA 15

Infraestrutura identificada

- XenonRecomp: recompilação PowerPC para C++.
- C++: código nativo.
- Android NDK: compilação ARM64.
- Runtime: compatibilidade com funções do Xbox 360.
- Vulkan: renderização gráfica.
- Kotlin: aplicativo Android.
- CMake: configuração de compilação.

O que pretendemos reaproveitar

- Estrutura de compilação.
- Ferramentas de desenvolvimento.
- Componentes genéricos do runtime.
- Sistema de renderização, após adaptação.
- Infraestrutura Android.
- Ferramentas de diagnóstico.

O que precisa ser desenvolvido para FIFA 15

- Recompilação do executável FIFA 15.
- Identificação das funções específicas.
- Mapeamento de endereços.
- Adaptação das chamadas do sistema.
- Compatibilidade gráfica e de áudio.
- Testes específicos do jogo.

Plataforma de destino

- Android 11 ou superior.
- ARM64.
- GPU Mali-G57 MC2 ou superior, ou Adreno 610 ou superior.
- 4 GB de RAM ou superior.

Regra do projeto

Não reutilizar código específico do PES como se fosse código do FIFA. Cada componente precisa ser analisado e validado.

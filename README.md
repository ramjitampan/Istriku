
# YUKIHANA

**A lightweight, local-first personal AI agent built for Linux.**

![C++](https://img.shields.io/badge/C++-20-00599C?style=flat-square&logo=cplusplus)
![Linux](https://img.shields.io/badge/Linux-Debian-A81D33?style=flat-square&logo=debian)
![Ollama](https://img.shields.io/badge/Inference-Ollama-black?style=flat-square)
![SQLite](https://img.shields.io/badge/Memory-SQLite-003B57?style=flat-square&logo=sqlite)
![Status](https://img.shields.io/badge/Status-Active_Development-2ea44f?style=flat-square)

## Character Preview

![Yukihana Character](assets/yukihana.png)

## Conversation Preview

![Yukihana Conversation](assets/speech-screen.png)
## Overview

Yukihana is a personal AI agent designed and developed by Ramzy Junfaris Hamonangan.

Unlike conventional chatbots, Yukihana is designed to combine natural conversation, persistent memory, personality-driven interaction, external knowledge retrieval, and controlled system interaction within a lightweight native architecture.

The project prioritizes privacy, resource efficiency, consistency, and personal customization over unnecessary complexity.

Its core is written in C++20 and runs natively on Debian Linux, using Ollama for local language model inference, SQLite for persistent memory, and libcurl for HTTP communication and response streaming.

No Python runtime, browser engine, or external frontend is required.

## Core Features

- Local inference powered by Qwen3 4B through Ollama.
- Configurable personality and behavior engine.
- Dynamic emotional and operational states.
- Persistent memory and conversation history.
- Context-aware memory retrieval.
- Native Ollama tool calling.
- Modular registry containing 21 agent tools.
- Filesystem and Linux system interaction.
- Application launching with permission enforcement.
- Internet search through Tavily.
- Public web content retrieval.
- Real-time NDJSON response streaming.
- Unix Domain Socket and standard I/O communication.
- Tool execution validation and confirmation.
- Cancellation, timeout handling, and graceful shutdown.
- Resource-conscious inference and tool orchestration.

## Architecture

```mermaid
flowchart TD
    U[User] --> C[C++ Agent Core]
    C <--> P[Personality Engine]
    C <--> B[Behavior Engine]
    C <--> M[SQLite Memory]
    C <--> O[Ollama API]
    O --> Q[Qwen3 4B]
    C <--> T[Tool Registry]
    T --> W[Web Search and Fetch]
    T --> F[Filesystem]
    T --> L[Linux System]
```

The C++ core is independent of the presentation layer. Future interfaces can communicate with the agent through its existing IPC protocol without duplicating inference, memory, or tool execution logic.

## Technology Stack

| Component | Technology |
|---|---|
| Core Engine | C++20 |
| Build System | CMake |
| Inference Runtime | Ollama |
| Language Model | Qwen3 4B |
| Persistent Memory | SQLite |
| HTTP Communication | libcurl |
| JSON Processing | nlohmann/json |
| Streaming Protocol | NDJSON |
| Local IPC | Unix Domain Socket |
| Web Search | Tavily API |
| Testing | CTest and Perl |
| Target Platform | Debian Linux |

## Agent Tools

Yukihana currently provides 21 tools across four categories.

| Category | Tools | Capabilities |
|---|---:|---|
| Knowledge | 4 | Web search, web fetch, calculation, date and time |
| Memory | 5 | Search, read, write, update, and delete memories |
| Filesystem | 8 | File and directory management |
| Linux | 4 | System information, application launching, terminal access, diagnostic commands |

Tool execution is subject to validation and configurable permissions. Destructive operations and restricted actions require explicit user confirmation.

## Performance and Resource Efficiency

Yukihana is developed with resource-constrained hardware in mind.

### Development Environment

| Hardware | Specification |
|---|---|
| Operating System | Debian Linux |
| System RAM | 8 GB |
| GPU | NVIDIA GeForce RTX 3050 |
| VRAM | 4 GB |
| Context Window | 4096 tokens |
| Generation Budget | 2048 tokens |

### Observed Runtime Performance

| Metric | Observed Result |
|---|---|
| C++ Core RSS | Approximately 11.35 MiB |
| GPU Layer Offload | 37/37 layers |
| Flash Attention | Enabled |
| KV Cache | Q8_0 |
| Automated Tests | 3/3 passed |
| Agent Tools | 21 |

The core memory measurement excludes Ollama, model weights, GPU memory, and other system processes.

These results were obtained on the development machine and may vary depending on configuration, workload, and hardware.

Inference optimization prioritizes response quality, correctness, and efficient resource utilization rather than speed alone.

## Project Structure

```text
Yukihana/
├── core/              # Native C++ agent implementation
│   ├── include/
│   ├── src/
│   └── tests/
├── config/            # Agent and runtime configuration
├── docs/              # Architecture and technical documentation
├── scripts/           # Live testing utilities
├── third_party/       # Required external components
├── workspace/         # Local agent-generated files
├── .gitignore
└── README.md
```

## Requirements

- Linux with support for `renameat2` and `close_range`.
- GCC 12 or newer.
- CMake 3.18 or newer.
- libcurl 7.85 or newer.
- SQLite.
- Ollama with the `qwen3:4b` model available locally.

Perl is required for certain automated tests but is not part of the agent runtime.

## Installation and Build

Install the required Debian packages:

```bash
sudo apt install build-essential cmake libcurl4-openssl-dev libsqlite3-dev perl curl
```

From the repository root, configure and compile the project:

```bash
cmake -S core -B build-v2
cmake --build build-v2 -j2
```

Run the automated tests:

```bash
ctest --test-dir build-v2 -V
```

CMake automatically selects the system SQLite library or the existing SQLite amalgamation within `third_party`.

The nlohmann/json header is provided in the repository.

Stop any running Yukihana server under the same user ID before executing smoke tests.

Do not remove legacy build directories containing existing personal memory databases unless their contents have been safely preserved.

## Running Yukihana

### 1. Start Ollama

Check whether the local Ollama server is available:

```bash
curl -fsS http://127.0.0.1:11434/api/tags
```

If the server is not running, start Ollama in a separate terminal:

```bash
OLLAMA_NO_CLOUD=1 \
OLLAMA_MODELS=/mnt/Hamonangan/modelsAI/Ollama \
OLLAMA_FLASH_ATTENTION=1 \
OLLAMA_KV_CACHE_TYPE=q8_0 \
OLLAMA_NUM_PARALLEL=1 \
OLLAMA_MAX_LOADED_MODELS=1 \
ollama serve
```

The model storage path above reflects the development environment. Adjust it according to your local installation.

### 2. Start the Agent

From the repository root:

```bash
./build-v2/yukihana config/config.json --stdio
```

Alternatively, start the Unix Domain Socket server:

```bash
./build-v2/yukihana
```

The standard I/O mode accepts one UTF-8 message per line.

Example interactions:

```text
Yuki, how much RAM is currently available?

Create a file named notes.txt containing a shopping list.

Open Zed.

What is 137 multiplied by 29?
```

Indonesian is the primary language used for personality development and conversation testing.

The protocol returns NDJSON events. Only `delta.text` represents streamed conversational output.

Review confirmation events before approving restricted actions.

## Built-in Commands

| Command | Description |
|---|---|
| `/sesi` | List up to 100 stored sessions |
| `/sesi kerja` | Select a session and retrieve its history |
| `/riwayat` | Display the 12 most recent conversation pairs |
| `/ingat pref_kopi pahit` | Propose or update a stored preference |
| `/ya` | Approve a pending action; other input rejects it |
| `/memori` | Display up to 32 global memory facts |
| `/sumber` | Display source titles and URLs from the latest session turn |
| `/batal` | Cancel the current operation |
| `/keluar` | Close the connection or exit standard I/O mode |

The default session is named `utama`.

Session names and memory keys accept 1–48 ASCII alphanumeric characters, underscores, or hyphens.

Each stored fact is limited to 256 bytes.

## Configuration

Copy the default configuration into a private local configuration file:

```bash
cp config/config.json config/local.json
```

Run Yukihana with the local configuration:

```bash
./build-v2/yukihana config/local.json --stdio
```

Relative paths are resolved against the current working directory.

Never store API keys or credentials inside tracked configuration files, conversation prompts, or chat history.

## Internet Knowledge

Yukihana supports Tavily for external information retrieval without requiring a separate language model.

To enable Tavily, provide `TAVILY_API_KEY` through the environment of the core process.

The following example uses Bash to read the key without displaying it or recording its value in shell history:

```bash
read -rs -p 'Tavily API key: ' TAVILY_API_KEY
echo
export TAVILY_API_KEY

./build-v2/yukihana config/config.json --stdio

unset TAVILY_API_KEY
```

Without a Tavily API key, the `web_search` tool is unavailable. Other local capabilities remain available.

Internet requests require user approval. Review the query or destination URL before confirmation.

The web search and fetch implementations have been tested with mocks. Live Tavily verification remains pending.

## Privacy and Security

Yukihana follows a local-first design.

- Language model inference runs locally through Ollama.
- Persistent memories and conversation history are stored locally.
- Restricted and destructive actions require authorization.
- External content is treated as untrusted data.
- Internet access is performed through explicitly controlled tools.
- Arbitrary shell execution and automatic privilege escalation are not enabled by default.

**Important:** SQLite conversation databases are not encrypted.

Keep private databases, API keys, credentials, and agent-generated personal files outside version control.

Only non-sensitive working files should be stored in the configured workspace directory.

## Diagnostics

Enable optional inference statistics:

```bash
YUKI_INFERENCE_STATS=1 \
./build-v2/yukihana config/config.json --stdio
```

Diagnostic information includes token counts, inference duration, completion status, and tool orchestration statistics.

The actual reasoning content is not recorded by the inference statistics feature.

## Live Testing

Run the optional greeting and conversation test:

```bash
bash scripts/live.sh
```

Test native tool calling:

```bash
bash scripts/live.sh tools
```

Run the live regression suite:

```bash
bash scripts/live.sh regression
```

The testing scripts use a temporary Ollama instance on `127.0.0.1:11578` and temporary databases before shutting down the test process.

No additional model downloads are required.

## Current Limitations

Yukihana is still under active development.

- Qwen3 4B may occasionally produce inaccurate or inconsistent conversational responses.
- Complex multi-step operations may reach the configured generation limit.
- Personality consistency and context grounding require further refinement.
- Live Tavily integration testing remains pending.
- The current interface uses standard I/O and Unix Domain Socket communication.

## Development Roadmap

- [x] Native C++20 core
- [x] Local Ollama inference
- [x] Persistent SQLite memory
- [x] Personality and behavior engine
- [x] Modular agent tool registry
- [x] Filesystem and Linux interaction
- [x] Tool permissions and confirmations
- [x] Streaming and IPC protocol
- [x] Inference and GPU optimization
- [ ] Live Tavily integration verification
- [ ] Rust automatic process launcher
- [ ] Rust-based custom TUI
- [ ] Animated half-body pixel art character
- [ ] Dynamic character expressions
- [ ] Waybar integration

The planned Rust interface will remain separate from the existing C++ agent engine.

## Documentation

- [Agent architecture, permissions and protocol](docs/agent.md)
- [V2 cleanup audit](docs/audit.md)
- [Removed legacy components](docs/removed.txt)

## Author

**Ramzy Junfaris Hamonangan**

An independent personal project exploring local artificial intelligence, native systems programming, agent architecture, and digital character interaction.

---

*Built to be personal. Designed to stay lightweight.*

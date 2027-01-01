# Contributing to TronGrid Lite

Thank you for your interest in contributing to TronGrid Lite! This document provides guidelines and information for contributors.

## Table of Contents

- [Code of Conduct](#code-of-conduct)
- [How to Contribute](#how-to-contribute)
    - [Reporting Bugs](#reporting-bugs)
    - [Suggesting Features](#suggesting-features)
    - [Pull Requests](#pull-requests)
- [Development Setup](#development-setup)
- [Coding Standards](#coding-standards)
- [Commit Messages](#commit-messages)
- [Documentation](#documentation)
- [Credit and Copyright](#credit-and-copyright)

---

## Code of Conduct

This project adheres to the Contributor Covenant Code of Conduct.
By participating, you are expected to uphold this code. Please see [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md) for details.

---

## How to Contribute

### Reporting Bugs

Before submitting a bug report:

1. Check the [existing issues](https://github.com/ai-quokka-wannabe/tron-grid-lite/issues) to avoid duplicates
2. Ensure you're using the latest version
3. Collect relevant information:
    - Operating system and version
    - GPU and driver version
    - Vulkan SDK version
    - Compiler and CMake preset used
    - Steps to reproduce
    - Expected vs actual behaviour

When submitting:

- Use the bug report template
- Provide a clear, descriptive title
- Include minimal reproduction steps
- Include Vulkan validation layer output if relevant

### Suggesting Features

We welcome feature suggestions! Before submitting:

1. Check [existing issues](https://github.com/ai-quokka-wannabe/tron-grid-lite/issues) and
   [discussions](https://github.com/ai-quokka-wannabe/tron-grid-lite/discussions) for similar ideas
2. Consider how the feature fits the project's [roadmap](TODO.md#roadmap-phases)
3. Prefer the simplest thing that works — the project is pre-1.0 and owes nobody compatibility

When submitting:

- Use the feature request template
- Explain the problem you're trying to solve
- Describe your proposed solution
- Consider alternatives you've thought about

### Pull Requests

#### Before You Start

1. Open an issue first to discuss significant changes
2. Fork the repository
3. Create a feature branch from `main`
4. Make your changes following our [coding standards](#coding-standards)

#### PR Requirements

- [ ] Code compiles without warnings on all relevant presets
- [ ] Code is formatted (`.clang-format`, clang-format 23.x - `pip install "clang-format~=23.1"`; CI refuses anything else)
- [ ] No Vulkan validation layer errors
- [ ] Documentation is updated if needed
- [ ] An entry added to `CHANGELOG.md` § Unreleased for anything user-visible
- [ ] Commit messages follow [conventional commits](#commit-messages)

#### PR Process

1. Submit your PR against the `main` branch
2. Fill out the PR template completely
3. Wait for CI to pass
4. Address any review feedback
5. Once approved, a maintainer will merge

---

## Development Setup

### Prerequisites

- C++20 compiler (MSVC 19.30+, GCC 12+, or Clang 15+)
- CMake 3.25+
- Ninja build system
- Python 3.10+ for the Link protocol check at configure time
- Vulkan SDK 1.4.357.0 (the version CI pins; `slangc` and `spirv-val` must be in its `bin`)
- rustup (Rust 1.99.1 is pinned by the Link submodule and installed on first use)
- XCB development headers (Linux only)

The complete, step-by-step guide - every version, every preset, the formatter and linter pins,
what CI runs and how to run it at home - is [docs/DEV_ENV_SETUP.md](docs/DEV_ENV_SETUP.md).

### Setup

Install the Vulkan SDK from [LunarG](https://vulkan.lunarg.com/), a C++20 compiler, CMake and Ninja.
On Linux also install the XCB development headers (`sudo apt-get install libxcb1-dev`).

Quick start (prerequisites already installed):

```bash
git clone --recurse-submodules https://github.com/ai-quokka-wannabe/tron-grid-lite.git
cd tron-grid-lite

# Windows
cmake --preset windows-msvc
cmake --build build/windows-msvc --config Debug

# Linux
sudo apt-get install libxcb1-dev
cmake --preset linux-x11-gcc
cmake --build build/linux-x11-gcc --config Debug
```

---

## Coding Standards

### C++ Style

- Follow `.clang-format` formatting (run clang-format before committing)
- Use C++20 features where appropriate
- Allman braces for functions and namespaces, attached for classes/structs/enums
- 4-space indentation, 170-column limit
- See [STYLE.md](STYLE.md) for the full style guide

### Naming Conventions

See [STYLE.md](STYLE.md) § Naming Conventions for the full table. Key rules:
camelCase functions, PascalCase types, `m_` member prefix, SCREAMING_SNAKE_CASE constants.

What things in this world are called — the Grid, Programs, creatures, the User, ticks, senses and
actions — is settled in [STYLE.md](STYLE.md) § Tron Naming, which also records why *Program* and
*programme* are both correct here and neither is to be "corrected" into the other.

### Code Comments

- Add comments for non-obvious logic
- Keep comments up to date with code changes
- Use British spelling in all documentation and comments

### British Spelling

Use British spelling in all documentation and user-facing text:

| American | British |
|----------|---------|
| color | colour |
| behavior | behaviour |
| organization | organisation |
| center | centre |
| license (noun) | licence |
| analyze | analyse |
| initialize | initialise |
| optimize | optimise |
| meter | metre |
| synchronize | synchronise |

**Note:** Code identifiers may use American spelling where it matches library/API conventions (e.g., Vulkan API names).

---

## Commit Messages

We use [Conventional Commits](https://www.conventionalcommits.org/). Format:

```text
<type>(<scope>): <description>

[optional body]

[optional footer(s)]
```

### Types

| Type | Description |
|------|-------------|
| `feat` | New feature |
| `fix` | Bug fix |
| `docs` | Documentation only |
| `style` | Formatting, no code change |
| `refactor` | Code change that neither fixes a bug nor adds a feature |
| `perf` | Performance improvement |
| `test` | Adding or updating tests |
| `chore` | Maintenance tasks |
| `ci` | CI/CD changes |

### Examples

```text
feat(vulkan): add swapchain creation

fix(window): correct X11 event handling on multi-monitor setups

docs: update README with build instructions

chore: update Vulkan SDK to 1.4.335.0
```

### Rules

- Use imperative mood ("Add feature" not "Added feature")
- Don't capitalise the first letter of the description
- No period at the end of the subject line
- Keep the subject line under 72 characters
- Reference issues in the footer: `Fixes #123`

---

## Documentation

### Types of Documentation

| Location | Purpose |
|----------|---------|
| `README.md` | User-facing overview and quick start |
| `CONTRIBUTING.md` | This file — contributor guidelines |
| `SECURITY.md` | Security policy and vulnerability reporting |
| `STYLE.md` | Code style conventions |
| `CHANGELOG.md` | User-facing change history |
| `docs/PERCEPTION.md` | How creatures perceive: sensor resolutions and the biology behind them |
| `docs/RELATED_WORK.md` | Prior art: what research labs build in this area, and what is unusual here |
| `docs/TOPOLOGY.md` | How the Grid becomes a world: the four repositories and the wire, on audited MMO practice |
| `docs/VISION.md` | What the Grid is for and where it is going: the long arc the organisation shares |
| `TODO.md` | Roadmap and open etapes |

### Updating Documentation

- Update `README.md` for user-facing changes
- Record *why* a non-trivial change was made in its `CHANGELOG.md` entry, not only what changed.
  There is no separate journal: it was a third copy of the same history and was removed
- Update code comments when changing public APIs
- Keep examples up to date and working
- Add an entry to `CHANGELOG.md` § Unreleased for anything user-visible

---

## Credit and Copyright

**Every contribution is credited.** The [Contributors](README.md#contributors) section of the README lists
everyone who has helped this repository, for any kind of contribution: code, documentation, bug reports,
reviews, ideas, answers in Discussions. It follows the [All Contributors](https://allcontributors.org/en/reference/specification/) specification
and is kept by hand, without a bot:

- In your pull request, add a row for yourself to the table: your name linked to your GitHub profile, and
  the emoji for what you contributed, from the [emoji key](https://allcontributors.org/en/reference/emoji-key/) (💻 code,
  📖 documentation, 🐛 bug reports, 👀 reviews, 🤔 ideas, 💬 answering questions, ⚠️ tests).
- Already in the table? Add the new emoji to your row.
- Contributions that are not pull requests, such as a bug report, a review or an answered question, are added
  by the maintainer.

The credit is yours to cite, on a CV or anywhere else.

**You keep your copyright.** There is no contributor licence agreement and no copyright assignment. By
opening a pull request you license your contribution under this repository's licence, the GNU General Public
License, version 3 or (at your option) any later version: the same terms as everything else here. What you
write stays yours and stays open; nobody can relicense it under other terms without your consent.

## Questions?

- Open a [Discussion](https://github.com/ai-quokka-wannabe/tron-grid-lite/discussions) for questions
- Check existing issues and discussions first
- Be patient — maintainers are volunteers

Thank you for contributing!

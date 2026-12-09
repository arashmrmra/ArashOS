# ArashOS

**A modular, portable software environment written in C.**

ArashOS is an experimental software infrastructure project focused on building a modular and portable environment.

It explores a hybrid architecture where independent components communicate through well-defined interfaces, keeping the core separate from platform-specific implementations.

## Philosophy

ArashOS follows a simple principle:

> A system should be built as a collection of independent components.

The project aims to provide a flexible foundation that can evolve without sacrificing portability, simplicity, and maintainability.

## Design Goals

- **Portability:** Support multiple operating systems through a platform abstraction layer.
- **Modularity:** Keep components independent and replaceable.
- **Simplicity:** Prefer clear interfaces and predictable behavior.
- **Extensibility:** Make it possible to introduce new services, tools, and applications.
- **Offline-first:** Avoid unnecessary dependencies on network connectivity.

## Architecture

ArashOS is designed around three primary layers:

```text
+--------------------------------------+
|             Applications             |
|       Shell / ArashLang / Tools       |
+--------------------------------------+
|              ArashOS Core             |
|       Types / Errors / Services       |
+--------------------------------------+
|          Platform Interface           |
|          Linux / Windows              |
+--------------------------------------+
```

### Platform Interface

Provides an abstraction between the core and the underlying operating system.

### ArashOS Core

Contains platform-independent functionality and shared system interfaces.

### Applications

Provides the environment for user-facing tools, the shell, and future language runtime components.

## Technology

| Component | Technology |
|---|---|
| Primary language | C |
| C standard | C11 |
| Build system | GNU Make |
| Compilers | GCC / Clang |

## Project Status

**Early Development — Experimental**

ArashOS is currently under active architectural development.

The initial focus is establishing the core structure, defining interfaces, and implementing the platform abstraction layer.

Features described as future goals are not necessarily implemented yet.

## Contributing

Contributions, ideas, and discussions are welcome.

Please discuss significant architectural changes before submitting major modifications.

## License

ArashOS is licensed under the **GNU General Public License v3.0 only (GPL-3.0-only)**.

See the [LICENSE](LICENSE) file for the complete license text.
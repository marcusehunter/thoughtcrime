<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime

Thoughtcrime is a lightweight C11 music player split into three core programs
and an optional settings editor:

- `recdep` — Records Department (ahead-of-time library scanner)
- `moart` — Ministry of Acoustic Reasoning Truth (background audio daemon)
- `tpd` — Thought Police Department (player window)
- `thoughtcrime-settings` — optional text-config editor package

See [docs/SPEC.md](docs/SPEC.md) for the design and [docs/BUILD.md](docs/BUILD.md)
for building with Podman.

## License

Original Thoughtcrime code is licensed under **PolyForm Noncommercial 1.0.0**
(see [LICENSE.md](LICENSE.md) and [NOTICE](NOTICE)).

Third-party libraries keep their own licenses and are **exempt** from PolyForm.
Their license texts live in `third_party/licenses/`.

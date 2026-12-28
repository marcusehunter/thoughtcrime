<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime

Thoughtcrime is a lightweight C11 music player split into three core programs
and an optional settings editor:

- `mom` — Ministry of Music (ahead-of-time library scanner)
- `moth` — Ministry of Truth, Heightened (background audio daemon)
- `tpd` — Thought Police Department (player window)
- `prefd` — optional text-config editor package

See [docs/SPEC.md](docs/SPEC.md) for the design and [docs/BUILD.md](docs/BUILD.md)
for building with Podman.

## License

Original Thoughtcrime code is licensed under **PolyForm Noncommercial 1.0.0**
(see [LICENSE.md](LICENSE.md) and [NOTICE](NOTICE)).

Third-party libraries keep their own licenses and are **exempt** from PolyForm.
Their license texts live in `third_party/licenses/`.

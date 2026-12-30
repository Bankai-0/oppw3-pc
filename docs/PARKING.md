# Estacionamento

Uma linha por pista: onde e por quê. Só é trabalhada se bloquear o portão do item atual.

- `docs/ROADMAP.md`: datado de 15/10; conferir o que a 1.5 já resolveu.
- `port/README.md` e `port/UPSTREAM.md`: ainda descrevem o The Last Guardian.
- `port/src/runtime_ngs2.c` `stream_grace`: contorno para a música cortar no início da missão; espera 2 s por dados atrasados (`TLG_NGS2_STREAM_WAIT_MS=0` desliga). Hipótese não confirmada; ver no log `NGS2: data for an ended voice`.

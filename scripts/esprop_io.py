"""Read esprop ROOT output into pandas, and convert it to parquet.

    import esprop_io as epio
    tracks  = epio.load("out.root", "tracks")
    samples = epio.load("out.root", "samples")
    muons   = epio.muons(tracks)
    E_at    = epio.energy_at(samples, tracks_subset, s_m=500.0)

    python esprop_io.py out.root outdir/     # -> outdir/{events,primaries,tracks,samples}.parquet

The parquet files carry footer metadata under the key b"earthshine" (JSON of
the run's `config` row plus stage="g4_rock_propagation"), following the
footer-as-database convention used elsewhere in EarthShine.
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

import numpy as np
import pandas as pd
import uproot

TREES = ("events", "primaries", "tracks", "samples")


def load(path, tree, columns=None, cut=None) -> pd.DataFrame:
    """Load one esprop ntuple as a DataFrame (string columns become str objects)."""
    t = uproot.open(path)[tree]
    arrs = t.arrays(columns, cut=cut, library="np")
    out = {}
    for k, v in arrs.items():
        out[k] = v.astype(str) if v.dtype == object else v
    return pd.DataFrame(out)


def load_many(paths, tree, **kw) -> pd.DataFrame:
    """Concatenate several output files; adds a `file` column so (file, event) is unique."""
    dfs = []
    for i, p in enumerate(paths):
        df = load(p, tree, **kw)
        df.insert(0, "file", i)
        dfs.append(df)
    return pd.concat(dfs, ignore_index=True)


def config(path) -> dict:
    df = load(path, "config")
    if df.empty:  # files from before the MT config-row fix
        return {}
    row = df.iloc[0].to_dict()
    return {k: (v.item() if hasattr(v, "item") else v) for k, v in row.items()}


def muons(tracks: pd.DataFrame) -> pd.DataFrame:
    return tracks[np.abs(tracks.pdg) == 13]


def energy_at(samples: pd.DataFrame, s_m: float) -> pd.DataFrame:
    """Kinetic energy of every sampled track after path length s_m (NaN if it stopped earlier).

    Uses the grid rows (flag 0) plus the end row (flag 1); linear interpolation.
    """
    out = []
    for (ev, tid), g in samples.groupby(["event", "trackID"], sort=False):
        g = g.sort_values("s_m")
        s, ke = g.s_m.to_numpy(), g.KE_GeV.to_numpy()
        val = np.interp(s_m, s, ke) if s_m <= s[-1] else np.nan
        out.append((ev, tid, int(g.pdg.iloc[0]), val))
    return pd.DataFrame(out, columns=["event", "trackID", "pdg", f"KE_at_{s_m:g}m_GeV"])


def to_parquet(path, outdir):
    import pyarrow as pa
    import pyarrow.parquet as pq

    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    meta = {"stage": "g4_rock_propagation", "source": str(path), **config(path)}
    for tree in TREES:
        df = load(path, tree)
        table = pa.Table.from_pandas(df, preserve_index=False)
        md = dict(table.schema.metadata or {})
        md[b"earthshine"] = json.dumps({**meta, "table": tree}).encode()
        pq.write_table(table.replace_schema_metadata(md), outdir / f"{tree}.parquet")
        print(f"{tree:10s} {len(df):>10d} rows -> {outdir / (tree + '.parquet')}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: esprop_io.py OUT.root OUTDIR")
    to_parquet(sys.argv[1], sys.argv[2])

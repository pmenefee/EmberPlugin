-- Resource nodes: typed ore/mineral deposits generated per chunk.
-- Each row records one deposit — its chunk, voxel origin, shape, and
-- how much harvestable material remains.

CREATE TABLE IF NOT EXISTS resource_nodes (
    id               UUID        PRIMARY KEY DEFAULT gen_random_uuid(),
    world_id         UUID        NOT NULL REFERENCES worlds(id) ON DELETE CASCADE,
    node_type        TEXT        NOT NULL,          -- "coal", "iron", "gold", etc.
    cx               INT         NOT NULL,
    cy               INT         NOT NULL,
    cz               INT         NOT NULL,
    lod              SMALLINT    NOT NULL DEFAULT 0,
    local_x          SMALLINT    NOT NULL,
    local_y          SMALLINT    NOT NULL,
    local_z          SMALLINT    NOT NULL,
    size_units       SMALLINT    NOT NULL CHECK (size_units BETWEEN 1 AND 10),
    shape            TEXT        NOT NULL CHECK (shape IN ('sphere', 'vein', 'blob')),
    amount_remaining FLOAT       NOT NULL DEFAULT 1.0 CHECK (amount_remaining BETWEEN 0 AND 1),
    created_at       TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS resource_nodes_world_chunk
    ON resource_nodes (world_id, cx, cy, cz, lod);

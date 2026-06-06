-- Phase 2 baseline schema for EmberPlugin metadata and world/chunk storage.

CREATE EXTENSION IF NOT EXISTS "uuid-ossp";

CREATE TABLE IF NOT EXISTS public.player_profile (
    player_id uuid PRIMARY KEY DEFAULT uuid_generate_v4(),
    player_name text NOT NULL UNIQUE,
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS idx_player_profile_created_at
    ON public.player_profile USING btree (created_at);

CREATE TABLE IF NOT EXISTS public.schema_migrations (
    filename text PRIMARY KEY,
    applied_at timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS public.worlds (
    id uuid PRIMARY KEY,
    seed int4 NOT NULL,
    width_chunks int4 NOT NULL,
    height_chunks int4 NOT NULL,
    depth_chunks int4 NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS public.chunks (
    world_id uuid NOT NULL,
    cx int4 NOT NULL,
    cy int4 NOT NULL,
    cz int4 NOT NULL,
    lod int4 NOT NULL,
    density_data bytea NOT NULL,
    material_data bytea NOT NULL,
    modified_at timestamptz NOT NULL DEFAULT now(),
    PRIMARY KEY (world_id, cx, cy, cz, lod),
    CONSTRAINT chunks_world_id_fkey FOREIGN KEY (world_id)
        REFERENCES public.worlds(id) ON DELETE CASCADE
);

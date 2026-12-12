#include "world/meta/WorldMetadataService.hpp"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <cstdio>

#ifdef EMBER_HAS_LIBPQ
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <libpq-fe.h>
#include <sstream>
#include <string>
#include <vector>
#endif

namespace ember::world::meta {

namespace {

#ifdef EMBER_HAS_LIBPQ

bool _is_query_ok(const ExecStatusType p_status) {
	return p_status == PGRES_TUPLES_OK || p_status == PGRES_COMMAND_OK;
}

std::string _to_utf8(const godot::String &p_value) {
	return std::string(p_value.utf8().get_data());
}

godot::String _from_utf8(const char *p_value) {
	if (p_value == nullptr) {
		return godot::String();
	}
	return godot::String::utf8(p_value);
}

godot::String _read_text_file(const std::filesystem::path &p_path) {
	std::ifstream stream(p_path, std::ios::in | std::ios::binary);
	if (!stream.is_open()) {
		return godot::String();
	}

	std::ostringstream buffer;
	buffer << stream.rdbuf();
	return godot::String::utf8(buffer.str().c_str());
}

std::vector<std::filesystem::path> _candidate_migration_dirs() {
	std::vector<std::filesystem::path> dirs;
	dirs.emplace_back(std::filesystem::path("database") / "postgres" / "migrations");
	dirs.emplace_back(std::filesystem::path("..") / "database" / "postgres" / "migrations");
	dirs.emplace_back(std::filesystem::path("..") / ".." / "database" / "postgres" / "migrations");
	return dirs;
}

godot::String _find_migration_sql(const godot::String &p_filename) {
	for (const std::filesystem::path &dir : _candidate_migration_dirs()) {
		const std::filesystem::path file_path = dir / std::string(p_filename.utf8().get_data());
		if (std::filesystem::exists(file_path)) {
			const godot::String sql = _read_text_file(file_path);
			if (!sql.is_empty()) {
				return sql;
			}
		}
	}

	return godot::String();
}

godot::PackedByteArray _decode_hex(const godot::String &p_hex) {
	std::string hex = std::string(p_hex.utf8().get_data());
	if (hex.rfind("\\x", 0) == 0) {
		hex = hex.substr(2);
	}

	if (hex.size() % 2 != 0) {
		return godot::PackedByteArray();
	}

	godot::PackedByteArray result;
	result.resize(static_cast<int>(hex.size() / 2));

	for (size_t i = 0; i < hex.size(); i += 2) {
		const std::string byte_text = hex.substr(i, 2);
		const uint8_t byte_value = static_cast<uint8_t>(std::strtoul(byte_text.c_str(), nullptr, 16));
		result.set(static_cast<int>(i / 2), byte_value);
	}

	return result;
}

godot::String _encode_hex(const godot::PackedByteArray &p_data) {
	std::ostringstream out;
	// Single backslash: bytea hex input format. Two would be read as an escaped backslash
	// and store the literal text "\x<hex>" instead of the raw bytes.
	out << "\\x";
	for (int i = 0; i < p_data.size(); ++i) {
		char buf[3] = {};
		std::snprintf(buf, sizeof(buf), "%02x", static_cast<unsigned int>(p_data[i]));
		out << buf;
	}
	return godot::String::utf8(out.str().c_str());
}

godot::Dictionary _row_to_world(PGresult *p_result, int p_row) {
	godot::Dictionary world;
	world.set("id", _from_utf8(PQgetvalue(p_result, p_row, 0)));
	world.set("seed", static_cast<int64_t>(std::strtoll(PQgetvalue(p_result, p_row, 1), nullptr, 10)));
	world.set("width_chunks", static_cast<int32_t>(std::strtol(PQgetvalue(p_result, p_row, 2), nullptr, 10)));
	world.set("height_chunks", static_cast<int32_t>(std::strtol(PQgetvalue(p_result, p_row, 3), nullptr, 10)));
	world.set("depth_chunks", static_cast<int32_t>(std::strtol(PQgetvalue(p_result, p_row, 4), nullptr, 10)));
	world.set("created_at", _from_utf8(PQgetvalue(p_result, p_row, 5)));
	return world;
}

godot::Dictionary _row_to_chunk(PGresult *p_result, int p_row) {
	godot::Dictionary chunk;
	chunk.set("world_id", _from_utf8(PQgetvalue(p_result, p_row, 0)));
	chunk.set("cx", static_cast<int32_t>(std::strtol(PQgetvalue(p_result, p_row, 1), nullptr, 10)));
	chunk.set("cy", static_cast<int32_t>(std::strtol(PQgetvalue(p_result, p_row, 2), nullptr, 10)));
	chunk.set("cz", static_cast<int32_t>(std::strtol(PQgetvalue(p_result, p_row, 3), nullptr, 10)));
	chunk.set("lod", static_cast<int32_t>(std::strtol(PQgetvalue(p_result, p_row, 4), nullptr, 10)));
	chunk.set("density_data", _decode_hex(_from_utf8(PQgetvalue(p_result, p_row, 5))));
	chunk.set("material_data", _decode_hex(_from_utf8(PQgetvalue(p_result, p_row, 6))));
	chunk.set("modified_at", _from_utf8(PQgetvalue(p_result, p_row, 7)));
	return chunk;
}

#endif

} // namespace

godot::String WorldMetadataService::describe() const {
	if (is_postgres_runtime_enabled()) {
		return "World metadata service phase 3 (postgres runtime enabled)";
	}
	return "World metadata service phase 3 (in-memory fallback)";
}

void WorldMetadataService::set_db_host(const godot::String &p_host)         { db_host     = p_host; }
godot::String WorldMetadataService::get_db_host() const                      { return db_host; }
void WorldMetadataService::set_db_port(const godot::String &p_port)         { db_port     = p_port; }
godot::String WorldMetadataService::get_db_port() const                      { return db_port; }
void WorldMetadataService::set_db_name(const godot::String &p_name)         { db_name     = p_name; }
godot::String WorldMetadataService::get_db_name() const                      { return db_name; }
void WorldMetadataService::set_db_user(const godot::String &p_user)         { db_user     = p_user; }
godot::String WorldMetadataService::get_db_user() const                      { return db_user; }
void WorldMetadataService::set_db_password(const godot::String &p_password) { db_password = p_password; }
godot::String WorldMetadataService::get_db_password() const                  { return db_password; }
void WorldMetadataService::set_db_sslmode(const godot::String &p_sslmode)   { db_sslmode  = p_sslmode; }
godot::String WorldMetadataService::get_db_sslmode() const                   { return db_sslmode; }

bool WorldMetadataService::has_connection_params() const {
	return !db_host.is_empty() && !db_name.is_empty() && !db_user.is_empty();
}

godot::String WorldMetadataService::build_connection_string() const {
	// libpq keyword=value format; single-quote each value and escape ' and \.
	auto escape = [](const godot::String &s) -> godot::String {
		godot::String r = "'";
		for (int i = 0; i < s.length(); ++i) {
			char32_t c = s[i];
			if (c == '\'' || c == '\\') r += "\\";
			r += s.substr(i, 1);
		}
		return r + "'";
	};
	return godot::String("host=")    + escape(db_host)
	     + " port="                  + escape(db_port)
	     + " dbname="                + escape(db_name)
	     + " user="                  + escape(db_user)
	     + " password="              + escape(db_password)
	     + " sslmode="               + escape(db_sslmode);
}

bool WorldMetadataService::is_postgres_runtime_enabled() const {
#ifdef EMBER_HAS_LIBPQ
	return true;
#else
	return false;
#endif
}

godot::Dictionary WorldMetadataService::get_last_error() const {
	return last_error;
}

void WorldMetadataService::set_error(const godot::String &p_code, const godot::String &p_message, const godot::String &p_detail) const {
	last_error.clear();
	last_error.set("code", p_code);
	last_error.set("message", p_message);
	if (!p_detail.is_empty()) {
		last_error.set("detail", p_detail);
	}
}

void WorldMetadataService::clear_error() const {
	last_error.clear();
}

godot::PackedStringArray WorldMetadataService::get_known_migrations() const {
	godot::PackedStringArray migrations;
	migrations.push_back("0001_initial_schema.sql");
	migrations.push_back("0002_chunks_modified_at_index.sql");
	migrations.push_back("0003_resource_nodes.sql");
	return migrations;
}

godot::PackedStringArray WorldMetadataService::get_applied_migrations() const {
	clear_error();

#ifdef EMBER_HAS_LIBPQ
	if (!has_connection_params()) {
		set_error("missing_connection_string", "Set db_host, db_name, db_user before querying applied migrations.");
		return godot::PackedStringArray();
	}

	PGconn *conn = PQconnectdb(_to_utf8(build_connection_string()).c_str());
	if (PQstatus(conn) != CONNECTION_OK) {
		set_error("db_connect_failed", "Failed to connect to Postgres.", _from_utf8(PQerrorMessage(conn)));
		PQfinish(conn);
		return godot::PackedStringArray();
	}

	const char *ensure_sql =
		"CREATE TABLE IF NOT EXISTS public.schema_migrations ("
		"filename text PRIMARY KEY,"
		"applied_at timestamptz NOT NULL DEFAULT now()"
		");";

	PGresult *ensure_res = PQexec(conn, ensure_sql);
	if (!_is_query_ok(PQresultStatus(ensure_res))) {
		set_error("db_query_failed", "Failed to prepare schema_migrations table.", _from_utf8(PQerrorMessage(conn)));
		PQclear(ensure_res);
		PQfinish(conn);
		return godot::PackedStringArray();
	}
	PQclear(ensure_res);

	PGresult *res = PQexec(conn, "SELECT filename FROM public.schema_migrations ORDER BY filename;");
	if (!_is_query_ok(PQresultStatus(res))) {
		set_error("db_query_failed", "Failed to read applied migrations.", _from_utf8(PQerrorMessage(conn)));
		PQclear(res);
		PQfinish(conn);
		return godot::PackedStringArray();
	}

	godot::PackedStringArray applied;
	const int rows = PQntuples(res);
	for (int i = 0; i < rows; ++i) {
		applied.push_back(_from_utf8(PQgetvalue(res, i, 0)));
	}

	PQclear(res);
	PQfinish(conn);
	return applied;
#else
	set_error("postgres_runtime_disabled", "Rebuild with libpq support to query applied migrations.");
	return godot::PackedStringArray();
#endif
}

godot::Dictionary WorldMetadataService::apply_migrations() {
	godot::Dictionary result;
	clear_error();

	if (!has_connection_params()) {
		set_error("missing_connection_string", "Set db_host, db_name, db_user before applying migrations.");
		result.set("success", false);
		result.set("error", get_last_error());
		return result;
	}

#ifdef EMBER_HAS_LIBPQ
	PGconn *conn = PQconnectdb(_to_utf8(build_connection_string()).c_str());
	if (PQstatus(conn) != CONNECTION_OK) {
		set_error("db_connect_failed", "Failed to connect to Postgres.", _from_utf8(PQerrorMessage(conn)));
		result.set("success", false);
		result.set("error", get_last_error());
		PQfinish(conn);
		return result;
	}

	PGresult *begin_res = PQexec(conn, "BEGIN;");
	if (!_is_query_ok(PQresultStatus(begin_res))) {
		set_error("db_query_failed", "Failed to start migration transaction.", _from_utf8(PQerrorMessage(conn)));
		PQclear(begin_res);
		PQfinish(conn);
		result.set("success", false);
		result.set("error", get_last_error());
		return result;
	}
	PQclear(begin_res);

	PGresult *ensure_res = PQexec(conn,
		"CREATE TABLE IF NOT EXISTS public.schema_migrations ("
		"filename text PRIMARY KEY,"
		"applied_at timestamptz NOT NULL DEFAULT now()"
		");");
	if (!_is_query_ok(PQresultStatus(ensure_res))) {
		set_error("db_query_failed", "Failed to ensure schema_migrations exists.", _from_utf8(PQerrorMessage(conn)));
		PQclear(ensure_res);
		PQexec(conn, "ROLLBACK;");
		PQfinish(conn);
		result.set("success", false);
		result.set("error", get_last_error());
		return result;
	}
	PQclear(ensure_res);

	PGresult *applied_res = PQexec(conn, "SELECT filename FROM public.schema_migrations ORDER BY filename;");
	if (!_is_query_ok(PQresultStatus(applied_res))) {
		set_error("db_query_failed", "Failed to query applied migrations in transaction.", _from_utf8(PQerrorMessage(conn)));
		PQclear(applied_res);
		PQexec(conn, "ROLLBACK;");
		PQfinish(conn);
		result.set("success", false);
		result.set("error", get_last_error());
		return result;
	}

	godot::PackedStringArray applied;
	const int applied_rows = PQntuples(applied_res);
	for (int i = 0; i < applied_rows; ++i) {
		applied.push_back(_from_utf8(PQgetvalue(applied_res, i, 0)));
	}
	PQclear(applied_res);

	const godot::PackedStringArray pending = get_pending_migrations(applied);
	godot::PackedStringArray applied_now;

	for (int i = 0; i < pending.size(); ++i) {
		const godot::String filename = pending[i];
		const godot::String sql = _find_migration_sql(filename);
		if (sql.is_empty()) {
			set_error("migration_file_missing", "Could not find migration file.", filename);
			PQexec(conn, "ROLLBACK;");
			PQfinish(conn);
			result.set("success", false);
			result.set("error", get_last_error());
			return result;
		}

		PGresult *migration_res = PQexec(conn, _to_utf8(sql).c_str());
		if (!_is_query_ok(PQresultStatus(migration_res))) {
			set_error("migration_failed", "Migration SQL execution failed.", _from_utf8(PQerrorMessage(conn)));
			PQclear(migration_res);
			PQexec(conn, "ROLLBACK;");
			PQfinish(conn);
			result.set("success", false);
			result.set("error", get_last_error());
			return result;
		}
		PQclear(migration_res);

		const std::string filename_utf8 = _to_utf8(filename);
		const char *params[1] = { filename_utf8.c_str() };
		PGresult *track_res = PQexecParams(
			conn,
			"INSERT INTO public.schema_migrations (filename) VALUES ($1) ON CONFLICT (filename) DO NOTHING;",
			1,
			nullptr,
			params,
			nullptr,
			nullptr,
			0);
		if (!_is_query_ok(PQresultStatus(track_res))) {
			set_error("migration_track_failed", "Failed to record applied migration.", _from_utf8(PQerrorMessage(conn)));
			PQclear(track_res);
			PQexec(conn, "ROLLBACK;");
			PQfinish(conn);
			result.set("success", false);
			result.set("error", get_last_error());
			return result;
		}
		PQclear(track_res);

		applied_now.push_back(filename);
	}

	PGresult *commit_res = PQexec(conn, "COMMIT;");
	if (!_is_query_ok(PQresultStatus(commit_res))) {
		set_error("db_query_failed", "Failed to commit migration transaction.", _from_utf8(PQerrorMessage(conn)));
		PQclear(commit_res);
		PQfinish(conn);
		result.set("success", false);
		result.set("error", get_last_error());
		return result;
	}
	PQclear(commit_res);
	PQfinish(conn);

	result.set("success", true);
	result.set("applied", applied_now);
	result.set("pending_count_before", pending.size());
	return result;
#else
	set_error("postgres_runtime_disabled", "Rebuild with libpq support to apply migrations.");
	result.set("success", false);
	result.set("error", get_last_error());
	return result;
#endif
}

godot::String WorldMetadataService::get_bootstrap_schema_sql() const {
	return
		"CREATE EXTENSION IF NOT EXISTS \"uuid-ossp\";\n"
		"CREATE TABLE IF NOT EXISTS public.schema_migrations (\n"
		"    filename text PRIMARY KEY,\n"
		"    applied_at timestamptz NOT NULL DEFAULT now()\n"
		");\n"
		"CREATE TABLE IF NOT EXISTS public.player_profile (\n"
		"    player_id uuid PRIMARY KEY DEFAULT uuid_generate_v4(),\n"
		"    player_name text NOT NULL UNIQUE,\n"
		"    created_at timestamptz NOT NULL DEFAULT now(),\n"
		"    updated_at timestamptz NOT NULL DEFAULT now()\n"
		");\n"
		"CREATE TABLE IF NOT EXISTS public.worlds (\n"
		"    id uuid PRIMARY KEY,\n"
		"    seed int4 NOT NULL,\n"
		"    width_chunks int4 NOT NULL,\n"
		"    height_chunks int4 NOT NULL,\n"
		"    depth_chunks int4 NOT NULL,\n"
		"    created_at timestamptz NOT NULL DEFAULT now()\n"
		");\n"
		"CREATE TABLE IF NOT EXISTS public.chunks (\n"
		"    world_id uuid NOT NULL REFERENCES public.worlds(id) ON DELETE CASCADE,\n"
		"    cx int4 NOT NULL,\n"
		"    cy int4 NOT NULL,\n"
		"    cz int4 NOT NULL,\n"
		"    lod int4 NOT NULL,\n"
		"    density_data bytea NOT NULL,\n"
		"    material_data bytea NOT NULL,\n"
		"    modified_at timestamptz NOT NULL DEFAULT now(),\n"
		"    PRIMARY KEY (world_id, cx, cy, cz, lod)\n"
		");\n";
}

godot::Dictionary WorldMetadataService::upsert_player_profile(const godot::String &p_player_name) {
	clear_error();

#ifdef EMBER_HAS_LIBPQ
	if (has_connection_params()) {
		PGconn *conn = PQconnectdb(_to_utf8(build_connection_string()).c_str());
		if (PQstatus(conn) == CONNECTION_OK) {
			const std::string player_name_utf8 = _to_utf8(p_player_name);
			const char *params[1] = { player_name_utf8.c_str() };
			PGresult *res = PQexecParams(
				conn,
				"INSERT INTO public.player_profile (player_name, updated_at) VALUES ($1, now()) "
				"ON CONFLICT (player_name) DO UPDATE SET updated_at = now() "
				"RETURNING player_id::text, player_name, created_at::text, updated_at::text;",
				1,
				nullptr,
				params,
				nullptr,
				nullptr,
				0);
			if (_is_query_ok(PQresultStatus(res)) && PQntuples(res) == 1) {
				godot::Dictionary profile;
				profile.set("player_id", _from_utf8(PQgetvalue(res, 0, 0)));
				profile.set("player_name", _from_utf8(PQgetvalue(res, 0, 1)));
				profile.set("created_at", _from_utf8(PQgetvalue(res, 0, 2)));
				profile.set("updated_at", _from_utf8(PQgetvalue(res, 0, 3)));
				PQclear(res);
				PQfinish(conn);
				return profile;
			}

			set_error("db_query_failed", "Failed to upsert player profile.", _from_utf8(PQerrorMessage(conn)));
			PQclear(res);
			PQfinish(conn);
			return godot::Dictionary();
		}

		set_error("db_connect_failed", "Failed to connect to Postgres.", _from_utf8(PQerrorMessage(conn)));
		PQfinish(conn);
		return godot::Dictionary();
	}
#endif

	for (int64_t i = 0; i < player_profiles.size(); ++i) {
		godot::Dictionary existing = player_profiles[i];
		if (godot::String(existing.get("player_name", "")) == p_player_name) {
			existing.set("updated_at", "now");
			player_profiles[i] = existing;
			return existing;
		}
	}

	godot::Dictionary profile;
	profile.set("player_id", make_local_uuid());
	profile.set("player_name", p_player_name);
	profile.set("created_at", "now");
	profile.set("updated_at", "now");

	player_profiles.append(profile);
	return profile;
}

godot::Dictionary WorldMetadataService::create_world(int64_t p_seed, int32_t p_width_chunks, int32_t p_height_chunks, int32_t p_depth_chunks) {
	clear_error();

#ifdef EMBER_HAS_LIBPQ
	if (has_connection_params()) {
		PGconn *conn = PQconnectdb(_to_utf8(build_connection_string()).c_str());
		if (PQstatus(conn) == CONNECTION_OK) {
			const std::string seed_utf8 = std::to_string(static_cast<long long>(p_seed));
			const std::string width_utf8 = std::to_string(p_width_chunks);
			const std::string height_utf8 = std::to_string(p_height_chunks);
			const std::string depth_utf8 = std::to_string(p_depth_chunks);
			const char *params[4] = {
				seed_utf8.c_str(),
				width_utf8.c_str(),
				height_utf8.c_str(),
				depth_utf8.c_str(),
			};

			// Let Postgres generate the UUID so every world gets a unique,
			// stable ID even across game restarts.
			PGresult *res = PQexecParams(
				conn,
				"INSERT INTO public.worlds (id, seed, width_chunks, height_chunks, depth_chunks) "
				"VALUES (gen_random_uuid(), $1::bigint, $2::int4, $3::int4, $4::int4) "
				"RETURNING id::text, seed::bigint::text, width_chunks::text, height_chunks::text, depth_chunks::text, created_at::text;",
				4,
				nullptr,
				params,
				nullptr,
				nullptr,
				0);

			if (_is_query_ok(PQresultStatus(res)) && PQntuples(res) == 1) {
				godot::Dictionary world = _row_to_world(res, 0);
				PQclear(res);
				PQfinish(conn);
				return world;
			}

			set_error("db_query_failed", "Failed to create world record.", _from_utf8(PQerrorMessage(conn)));
			PQclear(res);
			PQfinish(conn);
			return godot::Dictionary();
		}

		set_error("db_connect_failed", "Failed to connect to Postgres.", _from_utf8(PQerrorMessage(conn)));
		PQfinish(conn);
		return godot::Dictionary();
	}
#endif

	const godot::String world_id = make_local_uuid();
	godot::Dictionary world;
	world.set("id", world_id);
	world.set("seed", p_seed);
	world.set("width_chunks", p_width_chunks);
	world.set("height_chunks", p_height_chunks);
	world.set("depth_chunks", p_depth_chunks);
	world.set("created_at", "now");

	worlds.append(world);
	return world;
}

godot::Dictionary WorldMetadataService::get_world(const godot::String &p_world_id) const {
	clear_error();

#ifdef EMBER_HAS_LIBPQ
	if (has_connection_params()) {
		PGconn *conn = PQconnectdb(_to_utf8(build_connection_string()).c_str());
		if (PQstatus(conn) == CONNECTION_OK) {
			const std::string world_id_utf8 = _to_utf8(p_world_id);
			const char *params[1] = { world_id_utf8.c_str() };
			PGresult *res = PQexecParams(
				conn,
				"SELECT id::text, seed::bigint::text, width_chunks::text, height_chunks::text, depth_chunks::text, created_at::text "
				"FROM public.worlds WHERE id = $1::uuid;",
				1,
				nullptr,
				params,
				nullptr,
				nullptr,
				0);

			if (_is_query_ok(PQresultStatus(res))) {
				if (PQntuples(res) == 1) {
					godot::Dictionary world = _row_to_world(res, 0);
					PQclear(res);
					PQfinish(conn);
					return world;
				}

				PQclear(res);
				PQfinish(conn);
				return godot::Dictionary();
			}

			set_error("db_query_failed", "Failed to query world record.", _from_utf8(PQerrorMessage(conn)));
			PQclear(res);
			PQfinish(conn);
			return godot::Dictionary();
		}

		set_error("db_connect_failed", "Failed to connect to Postgres.", _from_utf8(PQerrorMessage(conn)));
		PQfinish(conn);
		return godot::Dictionary();
	}
#endif

	for (int64_t i = 0; i < worlds.size(); ++i) {
		godot::Dictionary world = worlds[i];
		if (godot::String(world.get("id", "")) == p_world_id) {
			return world;
		}
	}

	return godot::Dictionary();
}

godot::PackedStringArray WorldMetadataService::list_world_ids() const {
	clear_error();
	godot::PackedStringArray world_ids;

#ifdef EMBER_HAS_LIBPQ
	if (has_connection_params()) {
		PGconn *conn = PQconnectdb(_to_utf8(build_connection_string()).c_str());
		if (PQstatus(conn) == CONNECTION_OK) {
			PGresult *res = PQexec(conn, "SELECT id::text FROM public.worlds ORDER BY created_at ASC;");
			if (_is_query_ok(PQresultStatus(res))) {
				const int rows = PQntuples(res);
				for (int i = 0; i < rows; ++i) {
					world_ids.push_back(_from_utf8(PQgetvalue(res, i, 0)));
				}
				PQclear(res);
				PQfinish(conn);
				return world_ids;
			}

			set_error("db_query_failed", "Failed to list world IDs.", _from_utf8(PQerrorMessage(conn)));
			PQclear(res);
			PQfinish(conn);
			return godot::PackedStringArray();
		}

		set_error("db_connect_failed", "Failed to connect to Postgres.", _from_utf8(PQerrorMessage(conn)));
		PQfinish(conn);
		return godot::PackedStringArray();
	}
#endif

	for (int64_t i = 0; i < worlds.size(); ++i) {
		godot::Dictionary world = worlds[i];
		world_ids.push_back(godot::String(world.get("id", "")));
	}

	return world_ids;
}

godot::Dictionary WorldMetadataService::upsert_chunk(const godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod, const godot::PackedByteArray &p_density_data, const godot::PackedByteArray &p_material_data) {
	clear_error();

#ifdef EMBER_HAS_LIBPQ
	if (has_connection_params()) {
		PGconn *conn = PQconnectdb(_to_utf8(build_connection_string()).c_str());
		if (PQstatus(conn) == CONNECTION_OK) {
			const std::string world_id_utf8 = _to_utf8(p_world_id);
			const std::string cx_utf8 = std::to_string(p_cx);
			const std::string cy_utf8 = std::to_string(p_cy);
			const std::string cz_utf8 = std::to_string(p_cz);
			const std::string lod_utf8 = std::to_string(p_lod);
			const std::string density_utf8 = _to_utf8(_encode_hex(p_density_data));
			const std::string material_utf8 = _to_utf8(_encode_hex(p_material_data));
			const char *params[7] = {
				world_id_utf8.c_str(),
				cx_utf8.c_str(),
				cy_utf8.c_str(),
				cz_utf8.c_str(),
				lod_utf8.c_str(),
				density_utf8.c_str(),
				material_utf8.c_str(),
			};

			PGresult *res = PQexecParams(
				conn,
				"INSERT INTO public.chunks (world_id, cx, cy, cz, lod, density_data, material_data, modified_at) "
				"VALUES ($1::uuid, $2::int4, $3::int4, $4::int4, $5::int4, $6::bytea, $7::bytea, now()) "
				"ON CONFLICT (world_id, cx, cy, cz, lod) DO UPDATE SET "
				"density_data = EXCLUDED.density_data, material_data = EXCLUDED.material_data, modified_at = now() "
				"RETURNING world_id::text, cx::text, cy::text, cz::text, lod::text, "
				"encode(density_data, 'hex'), encode(material_data, 'hex'), modified_at::text;",
				7,
				nullptr,
				params,
				nullptr,
				nullptr,
				0);

			if (_is_query_ok(PQresultStatus(res)) && PQntuples(res) == 1) {
				godot::Dictionary chunk = _row_to_chunk(res, 0);
				PQclear(res);
				PQfinish(conn);
				return chunk;
			}

			set_error("db_query_failed", "Failed to upsert chunk record.", _from_utf8(PQerrorMessage(conn)));
			PQclear(res);
			PQfinish(conn);
			return godot::Dictionary();
		}

		set_error("db_connect_failed", "Failed to connect to Postgres.", _from_utf8(PQerrorMessage(conn)));
		PQfinish(conn);
		return godot::Dictionary();
	}
#endif

	godot::Dictionary chunk;
	chunk.set("world_id", p_world_id);
	chunk.set("cx", p_cx);
	chunk.set("cy", p_cy);
	chunk.set("cz", p_cz);
	chunk.set("lod", p_lod);
	chunk.set("density_data", p_density_data);
	chunk.set("material_data", p_material_data);
	chunk.set("modified_at", "now");

	for (int64_t i = 0; i < chunks.size(); ++i) {
		godot::Dictionary existing = chunks[i];
		if (matches_chunk_key(existing, p_world_id, p_cx, p_cy, p_cz, p_lod)) {
			chunks[i] = chunk;
			return chunk;
		}
	}

	chunks.append(chunk);
	return chunk;
}

godot::Dictionary WorldMetadataService::get_chunk(const godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const {
	clear_error();

#ifdef EMBER_HAS_LIBPQ
	if (has_connection_params()) {
		PGconn *conn = PQconnectdb(_to_utf8(build_connection_string()).c_str());
		if (PQstatus(conn) == CONNECTION_OK) {
			const std::string world_id_utf8 = _to_utf8(p_world_id);
			const std::string cx_utf8 = std::to_string(p_cx);
			const std::string cy_utf8 = std::to_string(p_cy);
			const std::string cz_utf8 = std::to_string(p_cz);
			const std::string lod_utf8 = std::to_string(p_lod);
			const char *params[5] = {
				world_id_utf8.c_str(),
				cx_utf8.c_str(),
				cy_utf8.c_str(),
				cz_utf8.c_str(),
				lod_utf8.c_str(),
			};

			PGresult *res = PQexecParams(
				conn,
				"SELECT world_id::text, cx::text, cy::text, cz::text, lod::text, "
				"encode(density_data, 'hex'), encode(material_data, 'hex'), modified_at::text "
				"FROM public.chunks WHERE world_id = $1::uuid AND cx = $2::int4 AND cy = $3::int4 AND cz = $4::int4 AND lod = $5::int4;",
				5,
				nullptr,
				params,
				nullptr,
				nullptr,
				0);

			if (_is_query_ok(PQresultStatus(res))) {
				if (PQntuples(res) == 1) {
					godot::Dictionary chunk = _row_to_chunk(res, 0);
					PQclear(res);
					PQfinish(conn);
					return chunk;
				}

				PQclear(res);
				PQfinish(conn);
				return godot::Dictionary();
			}

			set_error("db_query_failed", "Failed to query chunk record.", _from_utf8(PQerrorMessage(conn)));
			PQclear(res);
			PQfinish(conn);
			return godot::Dictionary();
		}

		set_error("db_connect_failed", "Failed to connect to Postgres.", _from_utf8(PQerrorMessage(conn)));
		PQfinish(conn);
		return godot::Dictionary();
	}
#endif

	for (int64_t i = 0; i < chunks.size(); ++i) {
		godot::Dictionary existing = chunks[i];
		if (matches_chunk_key(existing, p_world_id, p_cx, p_cy, p_cz, p_lod)) {
			return existing;
		}
	}

	return godot::Dictionary();
}

godot::Array WorldMetadataService::list_chunks_for_world(const godot::String &p_world_id) const {
	clear_error();
	godot::Array world_chunks;

#ifdef EMBER_HAS_LIBPQ
	if (has_connection_params()) {
		PGconn *conn = PQconnectdb(_to_utf8(build_connection_string()).c_str());
		if (PQstatus(conn) == CONNECTION_OK) {
			const std::string world_id_utf8 = _to_utf8(p_world_id);
			const char *params[1] = { world_id_utf8.c_str() };
			PGresult *res = PQexecParams(
				conn,
				"SELECT world_id::text, cx::text, cy::text, cz::text, lod::text, "
				"encode(density_data, 'hex'), encode(material_data, 'hex'), modified_at::text "
				"FROM public.chunks WHERE world_id = $1::uuid ORDER BY modified_at DESC;",
				1,
				nullptr,
				params,
				nullptr,
				nullptr,
				0);

			if (_is_query_ok(PQresultStatus(res))) {
				const int rows = PQntuples(res);
				for (int i = 0; i < rows; ++i) {
					world_chunks.append(_row_to_chunk(res, i));
				}
				PQclear(res);
				PQfinish(conn);
				return world_chunks;
			}

			set_error("db_query_failed", "Failed to list chunks for world.", _from_utf8(PQerrorMessage(conn)));
			PQclear(res);
			PQfinish(conn);
			return godot::Array();
		}

		set_error("db_connect_failed", "Failed to connect to Postgres.", _from_utf8(PQerrorMessage(conn)));
		PQfinish(conn);
		return godot::Array();
	}
#endif

	for (int64_t i = 0; i < chunks.size(); ++i) {
		godot::Dictionary existing = chunks[i];
		if (godot::String(existing.get("world_id", "")) == p_world_id) {
			world_chunks.append(existing);
		}
	}

	return world_chunks;
}

godot::PackedStringArray WorldMetadataService::get_pending_migrations(const godot::PackedStringArray &p_applied_migrations) const {
	godot::PackedStringArray pending;
	const godot::PackedStringArray known = get_known_migrations();

	for (int i = 0; i < known.size(); ++i) {
		const godot::String migration = known[i];
		bool already_applied = false;

		for (int j = 0; j < p_applied_migrations.size(); ++j) {
			if (p_applied_migrations[j] == migration) {
				already_applied = true;
				break;
			}
		}

		if (!already_applied) {
			pending.push_back(migration);
		}
	}

	return pending;
}

godot::String WorldMetadataService::get_upsert_chunk_sql() const {
	return
		"INSERT INTO public.chunks (world_id, cx, cy, cz, lod, density_data, material_data, modified_at)\n"
		"VALUES ($1::uuid, $2, $3, $4, $5, $6, $7, now())\n"
		"ON CONFLICT (world_id, cx, cy, cz, lod) DO UPDATE SET\n"
		"density_data = EXCLUDED.density_data,\n"
		"material_data = EXCLUDED.material_data,\n"
		"modified_at = now();\n";
}

bool WorldMetadataService::matches_chunk_key(const godot::Dictionary &p_chunk, const godot::String &p_world_id, int32_t p_cx, int32_t p_cy, int32_t p_cz, int32_t p_lod) const {
	return godot::String(p_chunk.get("world_id", "")) == p_world_id &&
		int32_t(p_chunk.get("cx", 0)) == p_cx &&
		int32_t(p_chunk.get("cy", 0)) == p_cy &&
		int32_t(p_chunk.get("cz", 0)) == p_cz &&
		int32_t(p_chunk.get("lod", 0)) == p_lod;
}

godot::String WorldMetadataService::make_local_uuid() {
	char buffer[37] = {};
	std::snprintf(buffer, sizeof(buffer), "00000000-0000-0000-0000-%012lld", static_cast<long long>(next_uuid_counter));
	++next_uuid_counter;
	return godot::String(buffer);
}

} // namespace ember::world::meta

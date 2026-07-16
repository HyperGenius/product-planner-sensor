// poc/edge-functions/sensor-ingest/index.ts
// Supabase Edge Function本体
//
// M5Stack(equipment-01)からのHTTP POSTを受け付け、共有シークレットを
// 検証したうえで service_role 権限でPostgresに書き込む。
// service_role key はこのFunction内(サーバー側)のみで使用し、
// M5Stack側には一切埋め込まない。
//
// リクエストボディの `type` フィールドで分岐する:
//   type: "sensor"    -> sensor_readings に1行insert
//   type: "heartbeat" -> device_heartbeats を upsert
//
// 必須環境変数 (supabase secrets set で設定):
//   DEVICE_SHARED_SECRET   M5Stackと共有する認証シークレット
//   SUPABASE_URL           (Edge Functionには自動注入される)
//   SUPABASE_SERVICE_ROLE_KEY (自動注入される)

import { createClient } from "https://esm.sh/@supabase/supabase-js@2";

const DEVICE_SHARED_SECRET = Deno.env.get("DEVICE_SHARED_SECRET") ?? "";
const SUPABASE_URL = Deno.env.get("SUPABASE_URL") ?? "";
const SUPABASE_SERVICE_ROLE_KEY = Deno.env.get("SUPABASE_SERVICE_ROLE_KEY") ?? "";

const supabase = createClient(SUPABASE_URL, SUPABASE_SERVICE_ROLE_KEY);

type SensorPayload = {
  type?: "sensor";
  equipment_id: string;
  window_start: string;
  window_end: string;
  rms?: number;
  peak?: number;
  is_operating: boolean;
};

type HeartbeatPayload = {
  type: "heartbeat";
  device_id: string;
};

function jsonResponse(body: unknown, status: number): Response {
  return new Response(JSON.stringify(body), {
    status,
    headers: { "Content-Type": "application/json" },
  });
}

function isValidSensorPayload(body: Record<string, unknown>): body is SensorPayload {
  return (
    typeof body.equipment_id === "string" &&
    typeof body.window_start === "string" &&
    typeof body.window_end === "string" &&
    typeof body.is_operating === "boolean" &&
    (body.rms === undefined || typeof body.rms === "number") &&
    (body.peak === undefined || typeof body.peak === "number")
  );
}

function isValidHeartbeatPayload(body: Record<string, unknown>): body is HeartbeatPayload {
  return typeof body.device_id === "string";
}

Deno.serve(async (req: Request) => {
  if (req.method !== "POST") {
    return jsonResponse({ error: "method not allowed" }, 405);
  }

  if (!DEVICE_SHARED_SECRET) {
    console.error("DEVICE_SHARED_SECRET is not configured");
    return jsonResponse({ error: "server misconfigured" }, 500);
  }

  const providedSecret = req.headers.get("x-device-secret") ?? "";
  if (providedSecret !== DEVICE_SHARED_SECRET) {
    return jsonResponse({ error: "unauthorized" }, 401);
  }

  let body: Record<string, unknown>;
  try {
    body = await req.json();
  } catch {
    return jsonResponse({ error: "invalid JSON body" }, 400);
  }

  const type = body.type === "heartbeat" ? "heartbeat" : "sensor";

  if (type === "heartbeat") {
    if (!isValidHeartbeatPayload(body)) {
      return jsonResponse({ error: "invalid heartbeat payload" }, 400);
    }

    const { error } = await supabase
      .from("device_heartbeats")
      .upsert(
        { device_id: body.device_id, last_seen_at: new Date().toISOString() },
        { onConflict: "device_id" },
      );

    if (error) {
      console.error("heartbeat upsert failed", error);
      return jsonResponse({ error: "insert failed" }, 500);
    }

    return jsonResponse({ ok: true }, 200);
  }

  if (!isValidSensorPayload(body)) {
    return jsonResponse({ error: "invalid sensor payload" }, 400);
  }

  const { error } = await supabase.from("sensor_readings").insert({
    equipment_id: body.equipment_id,
    window_start: body.window_start,
    window_end: body.window_end,
    rms: body.rms ?? null,
    peak: body.peak ?? null,
    is_operating: body.is_operating,
  });

  if (error) {
    console.error("sensor_readings insert failed", error);
    return jsonResponse({ error: "insert failed" }, 500);
  }

  return jsonResponse({ ok: true }, 200);
});

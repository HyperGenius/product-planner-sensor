-- sensor_readings / device_heartbeats のDDL
create table sensor_readings (
  id bigserial primary key,
  equipment_id text not null,
  window_start timestamptz not null,
  window_end timestamptz not null,
  rms float,
  peak float,
  is_operating boolean not null,
  created_at timestamptz default now()
);

create index sensor_readings_equipment_window_idx
  on sensor_readings (equipment_id, window_start desc);

create table device_heartbeats (
  device_id text primary key,
  last_seen_at timestamptz not null
);

-- ============================================================
-- 欠損監視 (device_heartbeats.last_seen_at の更新停止を検知)
-- ============================================================
-- 「デバイス無応答(ハートビート欠損)」を記録するテーブル。
-- pg_cron が一定間隔でチェックし、閾値を超えて last_seen_at が
-- 更新されていないデバイスをここに記録する。
-- 同一デバイスの未解消アラートを重複作成しないよう、
-- resolved_at が null の行がある間は再insertしない。
create table device_alerts (
  id bigserial primary key,
  device_id text not null,
  last_seen_at timestamptz not null,
  detected_at timestamptz not null default now(),
  resolved_at timestamptz
);

create index device_alerts_open_idx
  on device_alerts (device_id)
  where resolved_at is null;

-- 欠損監視チェック本体。pg_cron から定期実行される想定。
-- STALE_AFTER: これを超えて last_seen_at が更新されていなければ
-- 「デバイス無応答」とみなす(判定ウィンドウ・停止判定とは別軸)。
create or replace function check_stale_device_heartbeats(
  stale_after interval default interval '2 minutes'
) returns void
language plpgsql
as $$
begin
  -- 無応答が続いているデバイス: 未解決のアラートがなければ新規作成
  insert into device_alerts (device_id, last_seen_at)
  select h.device_id, h.last_seen_at
  from device_heartbeats h
  where h.last_seen_at < now() - stale_after
    and not exists (
      select 1 from device_alerts a
      where a.device_id = h.device_id
        and a.resolved_at is null
    );

  -- 復旧したデバイス: 未解決アラートを解消
  update device_alerts a
  set resolved_at = now()
  from device_heartbeats h
  where a.device_id = h.device_id
    and a.resolved_at is null
    and h.last_seen_at >= now() - stale_after;
end;
$$;

-- pg_cron / pg_net 拡張の有効化(Supabase Studio の Database > Extensions からも可)
-- create extension if not exists pg_cron;
-- create extension if not exists pg_net;

-- 1分ごとに欠損チェックを実行するジョブ登録(初回のみ実行すればよい)
-- select cron.schedule(
--   'check-stale-device-heartbeats',
--   '* * * * *',
--   $$ select check_stale_device_heartbeats(interval '2 minutes'); $$
-- );

-- Slack Webhook 等へ即時通知したい場合は、上記関数内で pg_net の
-- net.http_post を使って device_alerts への insert 後に呼び出す形で拡張する。
-- PoC段階では device_alerts テーブルを Supabase Studio で目視確認する運用で十分。

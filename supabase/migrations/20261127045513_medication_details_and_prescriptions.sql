begin;

create or replace function public.medication_schedule_times_valid(p_times jsonb)
returns boolean
language plpgsql
immutable
parallel safe
set search_path = ''
as $function$
declare
    v_count bigint;
    v_distinct_count bigint;
    v_invalid boolean;
begin
    if pg_catalog.jsonb_typeof(p_times) <> 'array' then return false; end if;
    v_count := pg_catalog.jsonb_array_length(p_times);
    if v_count > 12 then return false; end if;
    if v_count = 0 then return true; end if;
    select pg_catalog.count(*), pg_catalog.count(distinct item.time_value),
           coalesce(pg_catalog.bool_or(item.time_value is null or item.time_value !~ '^(0[0-9]|1[0-9]|2[0-3]):[0-5][0-9]$'), true)
      into v_count, v_distinct_count, v_invalid
      from pg_catalog.jsonb_array_elements_text(p_times) as item(time_value);
    return not v_invalid and v_count = v_distinct_count;
end;
$function$;
revoke all on function public.medication_schedule_times_valid(jsonb) from public, anon;
grant execute on function public.medication_schedule_times_valid(jsonb) to authenticated;

create table if not exists public.prescriptions (
    id uuid primary key default gen_random_uuid(),
    owner_user_id uuid not null default auth.uid() references auth.users (id) on delete cascade,
    title_diagnosis text not null default '' check (char_length(title_diagnosis) <= 160),
    doctor_name text not null default '' check (char_length(doctor_name) <= 120),
    issue_date date not null default current_date,
    validity_days integer check (validity_days between 1 and 3650),
    general_notes text not null default '' check (char_length(general_notes) <= 2000),
    created_at timestamptz not null default now(),
    updated_at timestamptz not null default now(),
    constraint prescriptions_id_owner_unique unique (id, owner_user_id)
);

create index if not exists prescriptions_owner_updated_idx
    on public.prescriptions (owner_user_id, updated_at desc);
alter table public.prescriptions enable row level security;
grant select, insert, update, delete on public.prescriptions to authenticated;
drop policy if exists prescriptions_select_owner on public.prescriptions;
create policy prescriptions_select_owner on public.prescriptions for select to authenticated
    using (owner_user_id = (select auth.uid()));
drop policy if exists prescriptions_insert_owner on public.prescriptions;
create policy prescriptions_insert_owner on public.prescriptions for insert to authenticated
    with check (owner_user_id = (select auth.uid()));
drop policy if exists prescriptions_update_owner on public.prescriptions;
create policy prescriptions_update_owner on public.prescriptions for update to authenticated
    using (owner_user_id = (select auth.uid()))
    with check (owner_user_id = (select auth.uid()));
drop policy if exists prescriptions_delete_owner on public.prescriptions;
create policy prescriptions_delete_owner on public.prescriptions for delete to authenticated
    using (owner_user_id = (select auth.uid()));

alter table public.medications
    add column if not exists active_ingredient text not null default '' check (char_length(active_ingredient) <= 120),
    add column if not exists concentration text not null default '' check (char_length(concentration) <= 80),
    add column if not exists pharmaceutical_form text not null default '' check (char_length(pharmaceutical_form) <= 80),
    add column if not exists administration_route text not null default '' check (char_length(administration_route) <= 80),
    add column if not exists amount_per_dose text not null default '' check (char_length(amount_per_dose) <= 80),
    add column if not exists ingestion_instructions text not null default '' check (char_length(ingestion_instructions) <= 500),
    add column if not exists current_stock integer check (current_stock >= 0),
    add column if not exists minimum_stock_alert integer check (minimum_stock_alert >= 0),
    add column if not exists prescription_id uuid,
    add column if not exists reminders_enabled boolean not null default true;

alter table public.medications add constraint medications_prescription_owner_fk
    foreign key (prescription_id, owner_user_id) references public.prescriptions(id, owner_user_id)
    on delete set null (prescription_id);

update public.medications set reminders_enabled = is_active where reminders_enabled is true;
alter table public.medications alter column prescribed_dose drop not null;
alter table public.medications alter column frequency set default '';
alter table public.medications drop constraint if exists medications_prescribed_dose_check;
alter table public.medications add constraint medications_prescribed_dose_check
    check (char_length(btrim(coalesce(prescribed_dose, ''))) <= 120);
alter table public.medications drop constraint if exists medications_frequency_check;
alter table public.medications add constraint medications_frequency_check
    check (frequency = '' or frequency in (
        'Diaria', 'Cada 2 días', 'Cada 3 días', 'Semanal', 'Cada 4 horas', 'Cada 6 horas',
        'Cada 8 horas', 'Cada 12 horas', 'Cada 24 horas'
    ));
alter table public.medications add constraint medications_reminder_schedule_check
    check (not reminders_enabled or (
        char_length(btrim(coalesce(prescribed_dose, ''))) between 1 and 120
        and frequency in ('Diaria', 'Cada 2 días', 'Cada 3 días', 'Semanal', 'Cada 4 horas',
            'Cada 6 horas', 'Cada 8 horas', 'Cada 12 horas', 'Cada 24 horas')
        and jsonb_array_length(schedule_times) between 1 and 12
    ));
alter table public.medications add constraint medications_minimum_stock_requires_stock
    check (minimum_stock_alert is null or current_stock is not null);

commit;

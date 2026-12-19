create table public.community_images (
    id uuid primary key default gen_random_uuid(),
    owner_id uuid not null references auth.users (id) on delete cascade,
    title text not null check (char_length(title) between 1 and 120),
    object_path text not null unique,
    tags text[] not null default '{}',
    is_nsfw boolean not null default false,
    is_published boolean not null default false,
    created_at timestamptz not null default now(),
    constraint community_images_owner_path
        check (split_part(object_path, '/', 1) = owner_id::text)
);

grant select on public.community_images to anon, authenticated;
grant insert, update, delete on public.community_images to authenticated;

create index community_images_browse_idx
    on public.community_images (created_at desc)
    where is_published;

create index community_images_tags_idx
    on public.community_images using gin (tags);

alter table public.community_images enable row level security;

create policy "Published safe images are browsable"
    on public.community_images for select
    using (is_published and not is_nsfw);

create policy "Signed-in users can browse published NSFW images"
    on public.community_images for select to authenticated
    using (is_published);

create policy "Owners can read their own images"
    on public.community_images for select to authenticated
    using (owner_id = (select auth.uid()));

create policy "Signed-in users can create their own images"
    on public.community_images for insert to authenticated
    with check (owner_id = (select auth.uid()));

create policy "Owners can edit their own images"
    on public.community_images for update to authenticated
    using (owner_id = (select auth.uid()))
    with check (owner_id = (select auth.uid()));

create policy "Owners can delete their own images"
    on public.community_images for delete to authenticated
    using (owner_id = (select auth.uid()));

insert into storage.buckets (id, name, public, file_size_limit, allowed_mime_types)
values (
    'community-images',
    'community-images',
    false,
    10485760,
    array['image/jpeg', 'image/png', 'image/webp']
)
on conflict (id) do update set
    public = excluded.public,
    file_size_limit = excluded.file_size_limit,
    allowed_mime_types = excluded.allowed_mime_types;

create policy "Users upload into their own folder"
    on storage.objects for insert to authenticated
    with check (
        bucket_id = 'community-images'
        and (storage.foldername(name))[1] = (select auth.uid())::text
    );

create policy "Users read their own original uploads"
    on storage.objects for select to authenticated
    using (
        bucket_id = 'community-images'
        and (storage.foldername(name))[1] = (select auth.uid())::text
    );

create policy "Users update their own uploads"
    on storage.objects for update to authenticated
    using (
        bucket_id = 'community-images'
        and (storage.foldername(name))[1] = (select auth.uid())::text
    )
    with check (
        bucket_id = 'community-images'
        and (storage.foldername(name))[1] = (select auth.uid())::text
    );

create policy "Users delete their own uploads"
    on storage.objects for delete to authenticated
    using (
        bucket_id = 'community-images'
        and (storage.foldername(name))[1] = (select auth.uid())::text
    );

create table public.ai_chat_usage (
    client_hash text not null,
    window_kind text not null check (window_kind in ('minute', 'day')),
    window_start timestamptz not null,
    request_count integer not null default 0,
    primary key (client_hash, window_kind, window_start)
);

alter table public.ai_chat_usage enable row level security;
revoke all on public.ai_chat_usage from anon, authenticated;

create or replace function public.consume_ai_chat_quota(p_client_hash text)
returns boolean
language plpgsql
security definer
set search_path = ''
as $$
declare
    minute_count integer;
    day_count integer;
    current_time timestamptz := now();
begin
    insert into public.ai_chat_usage (client_hash, window_kind, window_start, request_count)
    values (p_client_hash, 'minute', date_trunc('minute', current_time), 1)
    on conflict (client_hash, window_kind, window_start)
    do update set request_count = public.ai_chat_usage.request_count + 1
    returning request_count into minute_count;

    insert into public.ai_chat_usage (client_hash, window_kind, window_start, request_count)
    values (p_client_hash, 'day', date_trunc('day', current_time), 1)
    on conflict (client_hash, window_kind, window_start)
    do update set request_count = public.ai_chat_usage.request_count + 1
    returning request_count into day_count;

    return minute_count <= 8 and day_count <= 60;
end;
$$;

revoke all on function public.consume_ai_chat_quota(text) from public, anon, authenticated;
grant execute on function public.consume_ai_chat_quota(text) to service_role;

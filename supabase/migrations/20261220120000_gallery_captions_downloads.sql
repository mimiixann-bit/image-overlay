alter table public.community_images
    add column if not exists caption text not null default '',
    add column if not exists downloads integer not null default 0;

create or replace function public.increment_community_download(p_id uuid)
returns integer
language plpgsql
security definer
set search_path = ''
as $$
declare
    new_count integer;
begin
    update public.community_images
    set downloads = downloads + 1
    where id = p_id and is_published
    returning downloads into new_count;

    return coalesce(new_count, 0);
end;
$$;

grant execute on function public.increment_community_download(uuid) to anon, authenticated;

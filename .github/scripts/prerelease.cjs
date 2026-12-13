const fs = require('node:fs')
const crypto = require('node:crypto')

module.exports = async ({github, context, core}) => {
  const repo = context.repo
  const {repos, git} = github.rest
  const sha = context.sha
  const tag = 'prerelease'
  const ref = 'tags/' + tag
  const current = async () => (await git.getRef({...repo, ref: 'heads/main'})).data.object.sha === sha
  if (!await current()) return core.info('Skipped superseded main commit')

  const data = fs.readFileSync('CryoFix-win32.zip')
  const digest = crypto.createHash('sha256').update(data).digest('hex')
  const name = 'CryoFix-win32-' + sha.slice(0, 12) + '.zip'
  const releases = await github.paginate(repos.listReleases, {...repo, per_page: 100})
  let release = releases.find(r => r.tag_name === tag)
  if (release && !release.prerelease) throw Error('Reserved tag belongs to a stable release')

  // Stage the new asset before moving the tag or retiring the last successful build.
  if (!release) {
    release = (await repos.createRelease({...repo, tag_name: tag, target_commitish: sha,
      name: 'CryoFix prerelease', prerelease: true, draft: true})).data
  }
  const target = {...repo, release_id: release.id}
  const assets = await github.paginate(repos.listReleaseAssets, {...target, per_page: 100})
  const previous = assets.find(a => a.name === name)
  const same = previous && previous.state === 'uploaded' && previous.digest === 'sha256:' + digest
  const uploadName = previous && !same ? name.replace('.zip', '-' + context.runId + '-' + process.env.GITHUB_RUN_ATTEMPT + '.zip') : name
  const asset = same ? previous : (await repos.uploadReleaseAsset({...target, name: uploadName, data,
    headers: {'content-type': 'application/zip', 'content-length': data.length}})).data
  if (asset.state !== 'uploaded' || asset.size !== data.length ||
      (asset.digest && asset.digest !== 'sha256:' + digest)) throw Error('Archive verification failed')
  if (!await current()) {
    if (!same) await repos.deleteReleaseAsset({...repo, asset_id: asset.id})
    return core.info('A newer main commit arrived during upload')
  }

  let existing
  try {
    existing = (await git.getRef({...repo, ref})).data
  } catch (e) {
    if (e.status !== 404) throw e
  }
  if (!existing) await git.createRef({...repo, ref: 'refs/' + ref, sha})
  else if (existing.object.sha !== sha) await git.updateRef({...repo, ref, sha, force: true})

  const body = [
    'Automated Windows x86 build from ' + sha + '.',
    'Extract the ZIP beside Cryostasis.exe. Back up your existing CryoFix.ini first.',
    'SHA-256: `' + digest + '`'
  ].join('\n\n')
  const published = (await repos.updateRelease({...target, name: 'CryoFix prerelease · ' + sha.slice(0, 12),
    body, target_commitish: sha, draft: false, prerelease: true, make_latest: 'false'})).data
  core.info(published.html_url)
  for (const old of assets) {
    if (old.id !== asset.id && /^CryoFix-win32-[a-f0-9]{12}(-\d+-\d+)?\.zip$/.test(old.name))
      await repos.deleteReleaseAsset({...repo, asset_id: old.id})
  }
  // Keep stable releases, drafts and unrelated Git tags intact.
  for (const old of releases) {
    if (old.id === release.id || old.draft || !old.prerelease) continue
    const other = {...repo, release_id: old.id}
    const {data: latest} = await repos.getRelease(other)
    if (latest.prerelease && !latest.draft) await repos.deleteRelease(other)
  }
}

const repository = 'https://github.com/cyberz0mb/SaberTrials';

async function showRelease() {
  try {
    // The listing includes public betas, which GitHub's "latest" endpoint skips.
    const response = await fetch('https://api.github.com/repos/cyberz0mb/SaberTrials/releases?per_page=1');
    if (!response.ok) return;
    const [release] = await response.json();
    const title = document.querySelector('#build-title');
    const description = document.querySelector('#build-description');
    if (!release) {
      title.textContent = 'Awaiting the first public build';
      description.textContent = 'Public downloads will appear here when a build is published. Follow the development changelog for progress in the meantime.';
      return;
    }
    title.textContent = release.name || release.tag_name;
    const hasDownload = release.assets.some(asset => asset.state === 'uploaded');
    description.textContent = hasDownload
      ? 'Choose your package and read the patch notes on GitHub. Playing requires a copy of Jedi Academy.'
      : 'Read the release notes for this version on GitHub.';
    const link = document.querySelector('#build-link');
    link.href = repository + '/releases/tag/' + encodeURIComponent(release.tag_name);
    link.firstChild.textContent = hasDownload ? 'Download build ' : 'Release notes ';
  } catch {
    // The static release links remain usable when the public API is unavailable.
  }
}

const viewer = document.querySelector('dialog');
if (typeof viewer.showModal === 'function') {
  document.querySelectorAll('.capture').forEach(link => {
    link.addEventListener('click', event => {
      if (event.ctrlKey || event.metaKey || event.shiftKey || event.altKey) return;
      event.preventDefault();
      const photo = viewer.querySelector('#photo');
      photo.src = link.href;
      photo.alt = link.querySelector('img').alt;
      viewer.querySelector('h2').textContent = link.closest('article').querySelector('h3').textContent;
      viewer.showModal();
    });
  });
  viewer.querySelector('button').addEventListener('click', () => viewer.close());
  viewer.addEventListener('click', event => {
    if (event.target !== viewer) return;
    const bounds = viewer.getBoundingClientRect();
    if (event.clientX < bounds.left || event.clientX > bounds.right ||
        event.clientY < bounds.top || event.clientY > bounds.bottom) viewer.close();
  });
}

showRelease();

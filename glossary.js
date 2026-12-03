const form = document.querySelector('.filters');
const query = document.querySelector('#query');
const audience = document.querySelector('#audience');
const groups = Array.from(document.querySelectorAll('.cmd-group'), section => ({
  section,
  link: document.querySelector('aside a[href="#' + section.id + '"]'),
  entries: Array.from(section.querySelectorAll('li'), row => ({
    row,
    text: (section.querySelector('h2').textContent + ' ' + row.textContent).toLowerCase()
  }))
}));

function filterCommands() {
  const words = query.value.toLowerCase().trim().replace(/^[/\\]/, '').split(/\s+/).filter(Boolean);
  let matches = 0;
  for (const group of groups) {
    let visible = 0;
    for (const { row, text } of group.entries) {
      const hit = (!audience.value || row.dataset.role === audience.value) && words.every(word => text.includes(word));
      row.hidden = !hit;
      if (hit) visible++;
    }
    group.section.hidden = !visible;
    group.link.hidden = !visible;
    matches += visible;
  }
  document.querySelector('#results').textContent = matches + (matches === 1 ? ' entry' : ' entries');
  document.querySelector('#no-results').hidden = matches > 0;
}

function updateSearch() {
  filterCommands();
  const url = new URL(location.href);
  for (const [name, value] of [['q', query.value.trim()], ['role', audience.value]]) {
    if (value) url.searchParams.set(name, value);
    else url.searchParams.delete(name);
  }
  history.replaceState(null, '', url);
}

const params = new URLSearchParams(location.search);
query.value = params.get('q') || '';
audience.value = params.get('role') || '';
form.hidden = false;
filterCommands();
form.addEventListener('input', updateSearch);
form.addEventListener('submit', event => { event.preventDefault(); updateSearch(); });
form.addEventListener('reset', event => {
  event.preventDefault();
  query.value = '';
  audience.value = '';
  updateSearch();
  query.focus();
});

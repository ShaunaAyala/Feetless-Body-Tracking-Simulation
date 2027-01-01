import { config } from './config.js';
import { decimal, onLanguage, text } from './text.js';

const FILE = 'FBT-Simulation-Setup.exe';
const links = document.querySelectorAll('[data-download]');
const status = document.querySelector('#release');
const page = `${config.repository}/releases`;
let describe = () => '';

const point = address => links.forEach(link => (link.href = address));
const show = () => (status.textContent = describe());

const find = async () => {
	const answer = await fetch(`${page.replace('https://github.com/', 'https://api.github.com/repos/')}?per_page=10`, { headers: { accept: 'application/vnd.github+json' } });
	if (answer.status === 404) return null;
	if (!answer.ok) throw new Error(answer.status);
	for (const release of await answer.json()) {
		const file = release.assets.find(asset => asset.name === FILE && asset.browser_download_url.startsWith(`${page}/download/`));
		if (file) return { address: file.browser_download_url, version: release.tag_name.replace(/^v/, ''), size: file.size / 1e6 };
	}
	return null;
};

point(page);
onLanguage(show);
find()
	.then(found => {
		point(found?.address ?? '#install');
		describe = () => (found ? text('download.about', found.version, decimal(found.size)) : text('download.waiting'));
		show();
	})
	.catch(() => {});

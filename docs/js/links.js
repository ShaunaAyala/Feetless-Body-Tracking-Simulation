import { config } from './config.js';

for (const link of document.querySelectorAll('[data-link]')) {
	const address = config[link.dataset.link];
	if (!/^https:\/\//.test(address)) continue;
	link.href = address;
	link.hidden = false;
	if (link.dataset.link === 'download') document.querySelector('#waiting').hidden = true;
}

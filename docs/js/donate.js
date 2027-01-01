import { text } from './text.js';

const dialog = document.querySelector('#donate');

for (const button of document.querySelectorAll('[data-donate]')) button.addEventListener('click', () => dialog.showModal());
dialog.querySelector('[data-close]').addEventListener('click', () => dialog.close());
dialog.addEventListener('click', event => {
	if (event.target === dialog) dialog.close();
});

for (const button of dialog.querySelectorAll('[data-copy]')) {
	let timer = 0;
	button.addEventListener('click', async () => {
		try {
			await navigator.clipboard.writeText(button.dataset.copy);
		} catch {
			getSelection().selectAllChildren(button.parentElement.querySelector('p'));
			return;
		}
		clearTimeout(timer);
		button.textContent = text('donate.copied');
		button.classList.add('done');
		timer = setTimeout(() => {
			button.textContent = text('donate.copy');
			button.classList.remove('done');
		}, 2000);
	});
}

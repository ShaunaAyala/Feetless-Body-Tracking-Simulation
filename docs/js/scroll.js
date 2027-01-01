import { onLanguage, text } from './text.js';

const button = document.querySelector('#next');
const page = document.scrollingElement;
const sections = [...document.querySelectorAll('.hero, .band')];
const end = () => page.scrollHeight - innerHeight;

const stops = () => {
	const places = [];
	for (const section of sections) {
		const { top, height } = section.getBoundingClientRect();
		places.push(top + scrollY);
		if (section.classList.contains('tall')) places.push(top + scrollY + height - innerHeight);
	}
	return [...places.filter(place => place < end() - 80), end()];
};

const measure = () => {
	for (const section of sections) section.classList.toggle('tall', section.offsetHeight > innerHeight * 1.25);
	show();
};

const show = () => {
	const last = scrollY > end() - 24;
	button.classList.toggle('up', last);
	button.dataset.label = last ? 'scroll.top' : 'scroll.next';
	button.setAttribute('aria-label', text(button.dataset.label));
};

button.onclick = () => scrollTo({ top: button.classList.contains('up') ? 0 : stops().find(place => place > scrollY + 24) ?? end() });
addEventListener('scroll', show, { passive: true });
addEventListener('resize', measure);
new ResizeObserver(measure).observe(document.body);
onLanguage(show);

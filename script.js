const track = document.getElementById('track');

const images = [
    'img/showcase_1.jpg',
    'img/showcase_2.jpg',
    'img/showcase_3.jpg',
    'img/showcase_4.jpg',
    'img/showcase_5.jpg',
    'img/showcase_6.jpg',
    'img/showcase_7.jpg',
    'img/showcase_8.jpg',
];

const len = images.length;
let slidesHtml = '';

slidesHtml += `<div class="carousel-slide"><img src="${images[len - 2]}"></div>`;
slidesHtml += `<div class="carousel-slide"><img src="${images[len - 1]}"></div>`;

images.forEach(img => {
    slidesHtml += `<div class="carousel-slide"><img src="${img}"></div>`;
});

slidesHtml += `<div class="carousel-slide"><img src="${images[0]}"></div>`;
slidesHtml += `<div class="carousel-slide"><img src="${images[1]}"></div>`;

track.innerHTML = slidesHtml;

const slides = document.querySelectorAll('.carousel-slide');
let currentIndex = 2;
let isTransitioning = false;

function updateCarousel(instantly = false) {
    const isMobile = window.innerWidth <= 600;
    const slideWidth = isMobile ? 89 : 60; 
    const centerOffset = isMobile ? 5.5 : 20; 

    const translateVal = - (currentIndex * slideWidth) + centerOffset;

    track.style.transition = instantly ? 'none' : 'transform 0.5s ease-in-out';
    track.style.transform = `translateX(${translateVal}%)`;

    slides.forEach((slide, index) => {
        slide.style.transition = instantly ? 'none' : 'all 0.5s ease-in-out';
        slide.classList.remove('active');
        if(index === currentIndex) {
            slide.classList.add('active');
        }
    });
    
    if(instantly) {
        void track.offsetWidth; 
    }
}

updateCarousel(true);

document.getElementById('nextBtn').addEventListener('click', () => {
    if(isTransitioning) return;
    isTransitioning = true;
    currentIndex++;
    updateCarousel();
});

document.getElementById('prevBtn').addEventListener('click', () => {
    if(isTransitioning) return;
    isTransitioning = true;
    currentIndex--;
    updateCarousel();
});

track.addEventListener('transitionend', () => {
    isTransitioning = false;
    
    const totalSlides = slides.length;
    const realCount = images.length;

    if (currentIndex >= totalSlides - 2) {
        currentIndex = currentIndex - realCount; 
        updateCarousel(true);
    }
    else if (currentIndex < 2) {
        currentIndex = currentIndex + realCount; 
        updateCarousel(true);
    }
});

let touchStartX = 0;
let touchEndX = 0;

track.addEventListener('touchstart', e => {
    touchStartX = e.changedTouches[0].screenX;
});

track.addEventListener('touchend', e => {
    touchEndX = e.changedTouches[0].screenX;
    handleSwipe();
});

function handleSwipe() {
    if (touchEndX < touchStartX - 50) {
        document.getElementById('nextBtn').click();
    }
    if (touchEndX > touchStartX + 50) {
        document.getElementById('prevBtn').click();
    }
}

window.addEventListener('resize', () => updateCarousel(true));

document.addEventListener('click', (e) => {
    const summary = e.target.closest('details > summary');
    if (!summary) return;
    const el = summary.parentElement;
    const content = el.querySelector('.assembly-container');
    if (!content) return;

    e.preventDefault();
    if (el.hasAttribute('open')) {
        const startHeight = content.offsetHeight;
        content.style.height = `${startHeight}px`;
        requestAnimationFrame(() => {
            content.style.height = '0px';
            content.style.opacity = '0';
            content.style.paddingTop = '0';
            content.style.paddingBottom = '0';
            content.style.borderTopWidth = '0';
        });
        content.addEventListener('transitionend', function onEnd() {
            el.removeAttribute('open');
            content.style.removeProperty('height');
            content.style.removeProperty('opacity');
            content.style.removeProperty('padding-top');
            content.style.removeProperty('padding-bottom');
            content.style.removeProperty('border-top-width');
            content.removeEventListener('transitionend', onEnd);
        }, { once: true });
    } else {
        el.setAttribute('open', '');
        const endHeight = content.scrollHeight;
        content.style.height = '0px';
        content.style.opacity = '0';
        content.style.paddingTop = '0';
        content.style.paddingBottom = '0';
        content.style.borderTopWidth = '0';

        requestAnimationFrame(() => {
            content.style.height = `${endHeight}px`;
            content.style.opacity = '1';
            content.style.paddingTop = '15px';
            content.style.paddingBottom = '15px';
            content.style.borderTopWidth = '1px';
        });

        content.addEventListener('transitionend', function onEnd() {
            content.style.height = 'auto';
            content.style.removeProperty('opacity');
            content.style.removeProperty('padding-top');
            content.style.removeProperty('padding-bottom');
            content.style.removeProperty('border-top-width');
            content.removeEventListener('transitionend', onEnd);
        }, { once: true });
    }
});

const REPO = "f0nwa/Tinytosh";
let cachedReleaseData = null;
let releaseFetchFailed = false;

function renderReleaseInfo() {
    const loading = document.getElementById('loading-text');
    if (!loading) return;
    const isRu = document.documentElement.lang === 'ru';

    if (releaseFetchFailed) {
        loading.textContent = isRu
            ? "Не удалось загрузить прямые ссылки. Проверьте релизы на GitHub."
            : "Could not fetch direct links. Please verify on GitHub.";
        return;
    }
    if (!cachedReleaseData) {
        loading.textContent = isRu ? "Загрузка последней версии…" : "Fetching latest version...";
        return;
    }

    const data = cachedReleaseData;
    const winAsset = data.assets.find(a => a.name.endsWith('.exe') || a.name.endsWith('.msi'));
    const macAsset = data.assets.find(a => a.name.endsWith('.dmg'));
    const linAsset = data.assets.find(a => a.name.endsWith('.deb') || a.name.endsWith('.AppImage'));

    const btnWin = document.getElementById('btn-win');
    if (btnWin) {
        if (winAsset) {
            btnWin.href = winAsset.browser_download_url;
            btnWin.title = (isRu ? 'Скачать ' : 'Download ') + winAsset.name;
            btnWin.classList.remove('btn-disabled');
        } else {
            btnWin.classList.add('btn-disabled');
            btnWin.textContent = isRu ? "Win (не найдено)" : "Win (Not Found)";
        }
    }

    const btnMac = document.getElementById('btn-mac');
    if (btnMac) {
        if (macAsset) {
            btnMac.href = macAsset.browser_download_url;
            btnMac.title = (isRu ? 'Скачать ' : 'Download ') + macAsset.name;
            btnMac.classList.remove('btn-disabled');
        } else {
            btnMac.classList.add('btn-disabled');
            btnMac.textContent = isRu ? "Mac (не найдено)" : "Mac (Not Found)";
        }
    }

    const btnLin = document.getElementById('btn-linux');
    if (btnLin) {
        if (linAsset) {
            btnLin.href = linAsset.browser_download_url;
            btnLin.title = (isRu ? 'Скачать ' : 'Download ') + linAsset.name;
            btnLin.classList.remove('btn-disabled');
        } else {
            btnLin.classList.add('btn-disabled');
            btnLin.textContent = isRu ? "Linux (не найдено)" : "Linux (Not Found)";
        }
    }

    loading.textContent = isRu ? 'Последняя версия: ' : 'Latest Version: ';
    const strong = document.createElement('strong');
    strong.textContent = data.tag_name;
    loading.appendChild(strong);
    loading.style.color = "var(--accent)";
}

async function fetchLatestRelease() {
    renderReleaseInfo();
    try {
        const response = await fetch(`https://api.github.com/repos/${REPO}/releases/latest`);
        if (!response.ok) throw new Error("Network response was not ok: " + response.status);
        cachedReleaseData = await response.json();
        releaseFetchFailed = false;
    } catch (error) {
        console.error("Failed to fetch release:", error);
        releaseFetchFailed = true;
    }
    renderReleaseInfo();
}

window.addEventListener('tinytosh:langchange', renderReleaseInfo);
fetchLatestRelease();

const lightbox = document.createElement('div');
lightbox.className = 'lightbox';
lightbox.innerHTML = '<span class="lightbox-close">&times;</span><img src="" alt="">';
document.body.appendChild(lightbox);

const lightboxImg = lightbox.querySelector('img');
const lightboxClose = lightbox.querySelector('.lightbox-close');

function openLightbox(img) {
    lightboxImg.src = img.currentSrc || img.src;
    lightboxImg.alt = img.alt;
    lightbox.classList.add('active');
    document.body.style.overflow = 'hidden';
}

function closeLightbox() {
    lightbox.classList.remove('active');
    document.body.style.overflow = '';
}

function markZoomableImages() {
    document.querySelectorAll('img').forEach(img => {
        if (lightbox.contains(img)) return;
        img.classList.add('lightbox-zoomable');
    });
}
markZoomableImages();
window.addEventListener('tinytosh:langchange', markZoomableImages);

document.addEventListener('click', (e) => {
    const img = e.target.closest('img');
    if (!img || lightbox.contains(img)) return;
    openLightbox(img);
});

lightboxClose.addEventListener('click', closeLightbox);

lightbox.addEventListener('click', (e) => {
    if (e.target === lightbox) closeLightbox();
});

document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && lightbox.classList.contains('active')) closeLightbox();
});
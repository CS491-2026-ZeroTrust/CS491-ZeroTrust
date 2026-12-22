/* Add an entry here and a card appears automatically. */
const deliverables = [
    {
        title: "Project Information Form",
        date: "2026-10-23",
        path: "deliverables/CS491_Project_Information_Form_ZeroTrust.pdf"
    },
    {
        title: "Assessment of Innovation Form",
        date: "2026-10-23",
        path: "deliverables/ZeroTrust_Assessment_of_Innovation_Form_v4-signed.pdf"
    },
    {
        title: "Project Specification Document",
        date: "2026-11-23",
        path: "deliverables/T2615_Project_Specification_Document.docx"
    },
    {
        title: "Analysis and Requirements Report",
        date: "2026-12-18",
        path: "deliverables/T2615_Analysis_and_Requirements_Report.docx"
    }
];

const demos = [
    {
        title: "Interim Demo Presentation",
        date: "2026-12-22",
        path: "demos/ZeroTrust_Interim.pdf"
    }
];

function fileName(path) {
    return path.split("?")[0].split("/").pop();
}

function formatDate(iso) {
    const d = new Date(iso + "T00:00:00");
    return isNaN(d) ? iso : d.toLocaleDateString("en-US", { year: "numeric", month: "long", day: "numeric" });
}

function fileExtension(path) {
    const match = path.split("?")[0].match(/\.([^.]+)$/);
    return match ? match[1] : "file";
}

function createFileCard(item, { showPreview = false } = {}) {
    const card = document.createElement("div");
    card.className = "card deliverable-card";
    card.innerHTML = `
        <div class="deliverable-top">
            <h3 class="deliverable-title">${item.title}</h3>
            <span class="deliverable-date">${formatDate(item.date)}</span>
        </div>
        <div class="deliverable-bottom">
            <div class="file-info">
                <span class="file-name">${fileName(item.path)}</span>
                <span class="file-type">(.${fileExtension(item.path)})</span>
            </div>
            ${showPreview ? `<a href="${item.path}" class="download-btn" target="_blank" rel="noopener">View PDF</a>` : ""}
            <a href="${item.path}" class="download-btn" download>Download File</a>
        </div>`;
    return card;
}

function renderFileCards(containerId, items, options) {
    const container = document.getElementById(containerId);
    items.forEach(item => container.appendChild(createFileCard(item, options)));
}

renderFileCards("deliverables", deliverables);
renderFileCards("demos", demos, { showPreview: true });

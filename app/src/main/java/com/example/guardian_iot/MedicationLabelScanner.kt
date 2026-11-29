package com.example.guardian_iot

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.ColorMatrix
import android.graphics.ColorMatrixColorFilter
import android.graphics.ImageDecoder
import android.graphics.Paint
import android.media.ExifInterface
import android.net.Uri
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import com.google.mlkit.vision.common.InputImage
import com.google.mlkit.vision.text.Text
import com.google.mlkit.vision.text.TextRecognition
import com.google.mlkit.vision.text.latin.TextRecognizerOptions
import java.text.Normalizer
import java.io.File
import java.util.Locale
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicReference
import kotlin.math.abs
import kotlin.math.min

/** Una línea leída de la foto; el alto y la posición ayudan a ubicar el nombre y la dosis. */
data class OcrLine(val text: String, val heightPx: Int = 0, val topPx: Int = 0, val confidence: Float = 1f)

/** Lo que la app propone a partir de una caja o receta. Siempre se revisa antes de guardar. */
data class MedicationLabelGuess(
    val name: String = "",
    val presentation: String = "",
    val dose: String = "",
    val activeIngredient: String = "",
    val concentration: String = "",
    val pharmaceuticalForm: String = "",
    val administrationRoute: String = "",
    val amountPerDose: String = "",
    val ingestionInstructions: String = "",
    val currentStock: Int? = null,
    val minimumStockAlert: Int? = null,
    val frequency: String = "",
    val anchorTime: String = "",
    val instructions: String = "",
) {
    val isEmpty: Boolean
        get() = name.isBlank() && presentation.isBlank() && dose.isBlank() && activeIngredient.isBlank() &&
            concentration.isBlank() && pharmaceuticalForm.isBlank() && administrationRoute.isBlank() && amountPerDose.isBlank() &&
            ingestionInstructions.isBlank() && currentStock == null && minimumStockAlert == null && frequency.isBlank() && instructions.isBlank()
}

data class MedicationPrescriptionScan(
    val titleDiagnosis: String = "",
    val doctorName: String = "",
    val issueDate: String = "",
    val validityDays: Int? = null,
)

internal data class MedicationScanResult(
    val entries: List<MedicationLabelGuess>,
    val notes: String = "",
    val recognizedText: String = "",
    val prescription: MedicationPrescriptionScan = MedicationPrescriptionScan(),
)

internal enum class MedicationDocument { LABEL, PRESCRIPTION }

/** Punto de entrada desde el formulario hacia la cámara o la galería del teléfono. */
internal interface MedicationLabelScanner {
    fun takePhoto(document: MedicationDocument, onResult: (MedicationScanResult?, String?) -> Unit)
    fun pickFromGallery(document: MedicationDocument, onResult: (MedicationScanResult?, String?) -> Unit)
}

/**
 * Heurísticas sobre el texto de una caja o receta. No valida indicaciones médicas: solo propone
 * nombre, presentación, dosis escrita, frecuencia y una hora, que la persona confirma o corrige.
 */
object MedicationLabelParser {
    private val explicitName = Regex(
        "(?i)^(?:medicamento|nombre(?: del medicamento)?|rx|prescripci[oó]n|indicaci[oó]n(?:es)?)\\s*[:\\-–]\\s*(.{3,60})$",
    )
    private val explicitPresentation = Regex("(?i)^presentaci[oó]n\\s*[:\\-–]\\s*(.{2,60})$")
    private val containerPresentation = Regex(
        "(?i)\\b(?:cajas?|frasco|envase|tubo|bl[ií]ster|estuche|bolsa|gotero|jeringa(?: prellenada)?|aplicador|sachet)\\b.{0,40}",
    )
    // Solo plurales: "1 tableta" es una instrucción de toma, no una presentación.
    private val unitCountPresentation = Regex(
        "(?i)\\b\\d{1,4}\\s*(?:tabletas(?: recubiertas)?|grageas|c[aá]psulas(?: blandas| duras)?|comprimidos(?: recubiertos)?|sobres|sachets|parches|supositorios|ampolletas|[aá]mpulas|viales|aplicadores|plumas)\\b",
    )
    private val presentationNoise = Regex(
        "(?i)\\b(?:mantengase|conservese|alcance|temperatura|almacenar|proteger|luz|solar|ninos|prospecto|tomar|tome|administrar|aplicar|cada|dosis)\\b",
    )
    private val strength = Regex(
        "(?i)(?<![\\p{L}\\p{N}])(\\d{1,4}(?:[.,]\\d{1,3})?)\\s*(mg|mcg|µg|ug|g|ml|ui|u\\.?i\\.?|%)(?:\\s*/\\s*(?:(\\d{1,4}(?:[.,]\\d{1,3})?)\\s*)?(mg|ml|g))?(?![\\p{L}\\p{N}])",
    )
    private val containerWords = Regex(
        "(?i)\\b(?:caja|frasco|envase|tubo|bl[ií]ster|estuche|bolsa|gotero|jeringa|contenido|contiene|presentaci[oó]n|excipientes)\\b",
    )
    private val intervalHours = Regex(
        "(?i)\\bcada\\s+(\\d{1,2}|dos|tres|cuatro|seis|ocho|doce|veinticuatro)\\s*(?:horas?|hrs?|h)\\b",
    )
    private val compactInterval = Regex("(?i)\\bc\\s*/\\s*(\\d{1,2})\\s*(?:horas?|hrs?|h)\\b")
    private val qInterval = Regex("(?i)\\bq\\.?\\s*(\\d{1,2})\\s*(?:hs?|hrs?)\\b")
    private val intervalDays = Regex("(?i)\\bcada\\s+(\\d{1,2}|dos|tres)\\s*d[ií]as?\\b")
    private val dailyText = Regex("(?i)\\b(?:diaria|diario|diariamente|al d[ií]a|cada d[ií]a)\\b")
    private val weeklyText = Regex("(?i)\\b(?:semanal|una vez a la semana|cada semana)\\b")
    private val amPmTime = Regex("(?i)\\b(\\d{1,2})(?::(\\d{2}))?\\s*(a\\.?m\\.?|p\\.?m\\.?)\\b")
    private val atTime = Regex(
        "(?i)\\ba\\s+las?\\s+(\\d{1,2})(?::(\\d{2}))?\\s*(?:de la\\s+(ma[nñ]ana|tarde|noche))?\\b",
    )
    private val clockTime = Regex("\\b(?:[01]?\\d|2[0-3]):[0-5]\\d\\b")
    private val enumeration = Regex("^(?:\\d{1,2}[.)]|[-*•·])\\s*")
    private val whitespace = Regex("\\s+")
    private val instructionStart = Regex(
        "^(?:tomar|tome|administrar|aplicar|inyectar|usar|via|cada|por|durante|primera|dosis|indicaciones?|a las|con|antes|despues)\\b",
    )
    private val inlineInstruction = Regex(
        "(?iu)\\b(?:(?:tomar|tome|administrar|aplicar|inyectar|usar|v[ií]a\\s+oral|cada|durante)\\b|dosis\\s*:)",
    )
    private const val amountUnits = "tabletas?|c[aá]psulas?|comprimidos?|gotas?|ampolletas?|sobres?|pulsaciones?|mg|mcg|ml|ui"
    private val prescribedAmount = Regex(
        "(?iu)\\b(?:tomar|tome|administrar|aplicar|inyectar|usar|dosis\\s*:)\\s*(\\d+(?:[.,/]\\d+)?\\s*(?:$amountUnits))\\b",
    )
    private val amountWithDirections = Regex(
        "(?iu)(?<![\\p{L}\\p{N}/])(\\d+(?:[.,/]\\d+)?\\s*(?:$amountUnits))" +
            "\\s+(?=cada\\b|c/|por\\b|durante\\b|v[ií]a\\b|al d[ií]a\\b|(?:diaria(?:mente)?|diario)\\b)",
    )
    private val notesStart = Regex("^(?:notas?|observaciones|recomendaciones|indicaciones generales|proxima cita)\\b")
    private val documentField = Regex(
        "^(?:receta|paciente|fecha|diagnostico|firma|sello|cedula|medico|doctor|dra?\\.?|clinica|hospital|consultorio|telefono|edad|peso|tratamiento|medicamentos)\\b",
    )

    private val numberWords = mapOf(
        "dos" to 2, "tres" to 3, "cuatro" to 4, "seis" to 6, "ocho" to 8,
        "doce" to 12, "veinticuatro" to 24,
    )

    private val formWords = setOf(
        "tableta", "tabletas", "capsula", "capsulas", "comprimido", "comprimidos", "suspension",
        "jarabe", "solucion", "gotas", "crema", "gel", "polvo", "inyectable", "supositorio",
        "supositorios", "parche", "parches", "sobre", "sobres", "ampolleta", "ampolletas",
        "vial", "viales", "aerosol", "spray", "locion", "shampoo", "unguento", "pomada",
        "gragea", "grageas", "recubierta", "recubiertas", "recubierto", "recubiertos",
        "liberacion", "prolongada", "blanda", "blandas", "dura", "duras",
    )
    // Palabras que delatan texto de empaque, receta, publicidad o laboratorio y no el medicamento.
    private val stopWords = setOf(
        "mg", "ml", "mcg", "ug", "g", "ui", "kg", "caja", "cajas", "frasco", "frascos", "envase",
        "tubo", "blister", "estuche", "bolsa", "con", "para", "por", "sin", "de", "del", "la", "el",
        "los", "las", "y", "en", "via", "oral", "cada", "hora", "horas", "dia", "dias", "semana",
        "tomar", "tome", "administrar", "aplicar", "dosis", "indicacion", "indicaciones", "lote",
        "caducidad", "cad", "contenido", "contiene", "excipientes", "fabricante", "laboratorio",
        "laboratorios", "distribuido", "distribuidor", "farmaceutica", "generico", "medicamento",
        "nombre", "rx", "receta", "prescripcion", "paciente", "medico", "medica", "doctor",
        "doctora", "consultorio", "clinica", "hospital", "direccion", "telefono", "tel", "cedula",
        "especialidad", "fecha", "edad", "firma", "sello", "atentamente", "mantengase", "conservese",
        "almacenar", "temperatura", "ambiente", "proteger", "luz", "solar", "ninos", "alcance",
        "leer", "prospecto", "advertencia", "advertencias", "precauciones", "contraindicaciones",
        "registro", "numero", "clave", "marca", "hecho", "mexico", "cofepris", "salud",
        "secretaria", "servicio", "gobierno", "uso", "humano", "venta", "bajo", "libre", "casa",
        "lab", "genomma", "sanofi", "pfizer", "bayer", "novartis", "roche", "merck", "astrazeneca",
        "gsk", "boehringer", "liomont", "pisa", "senosiain", "silanes", "carnot", "teva",
        "armstrong", "chinoin", "raam", "opella", "grunenthal", "stendhal", "kendrick", "mylan",
        "viatris", "alivio", "rapido", "rapida", "dolor", "fiebre", "gripe", "tos", "resfriado",
        "nueva", "nuevo", "formula", "forte", "extra", "fuerte", "max", "plus", "sabor", "menta",
        "limon", "naranja", "azucar", "gratis", "promocion", "precio", "descuento", "farmacia",
        "ahorro", "oferta", "frasco", "aerosol", "total", "doble", "triple", "mini", "compacto",
    )

    private data class CatalogEntry(val key: List<String>, val folded: List<String>, val display: String)

    private data class DoseCandidate(
        val value: String,
        val index: Int,
        val height: Int,
        val nearName: Boolean,
    )

    /** Nombres frecuentes en recetas y cajas de México; se usan para corregir lecturas dudosas. */
    private val catalogNames = listOf(
        "Paracetamol", "Acetaminofén", "Ibuprofeno", "Naproxeno", "Diclofenaco", "Ketorolaco",
        "Celecoxib", "Tramadol", "Ácido acetilsalicílico", "Metamizol", "Losartán",
        "Losartán potásico", "Enalapril", "Enalapril maleato", "Captopril", "Valsartán",
        "Telmisartán", "Amlodipino", "Amlodipino besilato", "Nifedipino", "Verapamilo",
        "Metoprolol", "Metoprolol succinato", "Metoprolol tartrato", "Carvedilol", "Propranolol",
        "Bisoprolol", "Atenolol", "Hidroclorotiazida", "Furosemida", "Espironolactona",
        "Atorvastatina", "Atorvastatina cálcica", "Rosuvastatina", "Rosuvastatina cálcica",
        "Simvastatina", "Pravastatina", "Metformina", "Metformina clorhidrato",
        "Clorhidrato de metformina", "Glibenclamida", "Glimepirida", "Sitagliptina",
        "Dapagliflozina", "Empagliflozina", "Levotiroxina", "Omeprazol", "Pantoprazol",
        "Esomeprazol", "Ranitidina", "Famotidina", "Sucralfato", "Metoclopramida", "Ondansetrón",
        "Domperidona", "Loperamida", "Salbutamol", "Beclometasona", "Budesonida", "Montelukast",
        "Loratadina", "Cetirizina", "Clorfeniramina", "Difenhidramina", "Amoxicilina",
        "Amoxicilina ácido clavulánico", "Azitromicina", "Claritromicina", "Eritromicina",
        "Cefalexina", "Cefuroxima", "Ceftriaxona", "Ciprofloxacino", "Levofloxacino",
        "Trimetoprima sulfametoxazol", "Metronidazol", "Nitrofurantoína", "Fluconazol",
        "Itraconazol", "Aciclovir", "Valaciclovir", "Oseltamivir", "Sertralina",
        "Sertralina clorhidrato", "Fluoxetina", "Paroxetina", "Escitalopram", "Citalopram",
        "Venlafaxina", "Duloxetina", "Amitriptilina", "Mirtazapina", "Alprazolam", "Clonazepam",
        "Lorazepam", "Diazepam", "Zolpidem", "Quetiapina", "Risperidona", "Olanzapina",
        "Haloperidol", "Levodopa carbidopa", "Carbamazepina", "Ácido valproico",
        "Valproato de sodio", "Lamotrigina", "Levetiracetam", "Fenitoína", "Gabapentina",
        "Pregabalina", "Sumatriptán", "Alopurinol", "Colchicina", "Prednisona", "Prednisolona",
        "Dexametasona", "Hidrocortisona", "Warfarina", "Rivaroxabán", "Apixabán", "Clopidogrel",
        "Ticagrelor", "Sildenafilo", "Tadalafilo", "Tamsulosina", "Tamsulosina clorhidrato",
        "Finasterida", "Oxibutinina", "Tolterodina", "Sulfato ferroso", "Ácido fólico",
        "Vitamina D", "Vitamina D3", "Vitamina B12", "Complejo B", "Carbonato de calcio",
        "Cloruro de potasio", "Hidróxido de aluminio", "Hidróxido de magnesio", "Lactulosa",
        "Bisacodilo", "Senósidos", "Glicerina", "Insulina glargina", "Insulina lispro",
        "Insulina NPH", "Donepezilo", "Memantina", "Rivastigmina",
        "Tempra", "Tafirol", "Advil", "Motrin", "Aspirina", "Buscapina", "Neomelubrina", "Tabcin",
        "Panadol", "Desenfriol", "Sal de Uvas Picot", "Voltaren", "Enantyum", "Cozaar", "Micardis",
        "Norvasc", "Glucophage", "Losec", "Amoxil", "Augmentin", "Zithromax", "Bactrim", "Flagyl",
        "Diflucan", "Zoloft", "Prozac", "Lexapro", "Rivotril", "Xanax", "Seroquel", "Eutirox",
        "Zocor", "Lipitor", "Crestor", "Januvia", "Jardiance", "Forxiga", "Plavix", "Eliquis",
        "Xarelto", "Ventolin", "Flixotide", "Singulair", "Zyrtec", "Claritin", "Allegra",
    )

    private val catalog: List<CatalogEntry> = catalogNames
        .map { display ->
            val key = tokenize(display)
            CatalogEntry(key, key.map(::foldOcr), display)
        }
        .filter { it.key.isNotEmpty() }
        .sortedWith(compareByDescending<CatalogEntry> { it.key.size }.thenByDescending { it.display.length })

    fun parse(lines: List<OcrLine>): MedicationLabelGuess = parseEntry(clean(lines))

    internal fun readDocument(lines: List<OcrLine>, document: MedicationDocument): MedicationScanResult {
        if (document == MedicationDocument.LABEL) {
            val label = parse(lines).copy(frequency = "", anchorTime = "")
            return MedicationScanResult(
                entries = listOfNotNull(label.takeIf { !it.isEmpty }),
                recognizedText = lines.joinToString("\n") { it.text }.take(8_000),
            )
        }
        val entries = mutableListOf<MedicationLabelGuess>()
        val notes = mutableListOf<String>()
        val currentLines = mutableListOf<OcrLine>()
        var currentName: String? = null
        var readingNotes = false

        fun finishMedication() {
            currentName?.let { name ->
                val parsed = parseEntry(currentLines, name)
                val concentrationLines = mutableListOf<OcrLine>()
                val directions = mutableListOf<String>()
                currentLines.forEachIndexed { index, line ->
                    val text = line.text
                    val firstStrength = strength.find(text)
                    val directedAmount = amountWithDirections.find(text)?.takeUnless {
                        index == 0 && it.range.first == firstStrength?.range?.first
                    }
                    val inline = listOfNotNull(inlineInstruction.find(text), directedAmount)
                        .minByOrNull { it.range.first }?.range?.first
                    if (index == 0 || firstStrength?.range?.first == 0 &&
                        (inline == null || inline > 0)) {
                        concentrationLines += line.copy(text = if (inline == null) text else text.take(inline))
                        if (inline != null) directions += text.substring(inline)
                    } else if (!explicitPresentation.matches(text) && !containerWords.containsMatchIn(normalize(text))) {
                        directions += text
                    }
                }
                val instructions = directions.joinToString("\n")
                val amount = (prescribedAmount.find(instructions) ?: amountWithDirections.find(instructions))
                    ?.groupValues?.get(1).orEmpty()
                val concentration = pickDose(concentrationLines, name)
                val presentation = parsed.presentation
                entries += parsed.copy(
                    dose = amount,
                    concentration = concentration,
                    amountPerDose = amount,
                    presentation = presentation,
                    administrationRoute = pickAdministrationRoute(instructions),
                    ingestionInstructions = pickIngestionInstructions(instructions),
                    frequency = pickFrequency(instructions),
                    anchorTime = pickAnchorTime(instructions),
                    instructions = instructions.take(1_024),
                )
            }
            currentName = null
            currentLines.clear()
        }

        val prepared = lines.mapNotNull { raw ->
            clean(listOf(raw)).singleOrNull()?.let { it to enumeration.containsMatchIn(raw.text.trim()) }
        }
        prepared.forEachIndexed { index, (line, enumerated) ->
            val normalized = normalize(line.text)
            val nextText = prepared.getOrNull(index + 1)?.first?.text.orEmpty()
            val hasContinuation = !readingNotes && (strength.find(nextText)?.range?.first == 0 ||
                prescribedAmount.containsMatchIn(nextText) || amountWithDirections.containsMatchIn(nextText))
            val name = prescriptionName(line, enumerated && !readingNotes, hasContinuation)
            when {
                notesStart.containsMatchIn(normalized) -> {
                    finishMedication()
                    readingNotes = true
                    notes += line.text
                }
                documentField.containsMatchIn(normalized) -> {
                    finishMedication()
                    readingNotes = false
                }
                readingNotes -> notes += line.text
                name != null -> {
                    finishMedication()
                    readingNotes = false
                    currentName = name
                    currentLines += line
                }
                currentName != null -> currentLines += line
            }
        }
        finishMedication()
        return MedicationScanResult(
            entries.distinct(),
            notes.joinToString("\n").take(2_000),
            lines.joinToString("\n") { it.text }.take(8_000),
            prescription = parsePrescriptionDetails(lines),
        )
    }

    private fun parsePrescriptionDetails(lines: List<OcrLine>): MedicationPrescriptionScan {
        fun labeled(pattern: Regex): String = lines.firstNotNullOfOrNull { line ->
            pattern.find(line.text)?.groupValues?.getOrNull(1)?.trim()?.takeIf(String::isNotBlank)
        }.orEmpty()
        val dateIndex = lines.indexOfFirst { Regex("(?i)\\b(?:fecha|emisi[oó]n|emitida|expedida)\\b").containsMatchIn(it.text) }
        val dateLine = if (dateIndex < 0) "" else lines.drop(dateIndex).take(2).joinToString(" ") { it.text }
        val dateMatch = Regex("\\b(\\d{1,2})[/-](\\d{1,2})[/-](\\d{2,4})\\b").find(dateLine)
        val date = dateMatch?.let { match ->
            val day = match.groupValues[1].toIntOrNull()
            val month = match.groupValues[2].toIntOrNull()
            val rawYear = match.groupValues[3].toIntOrNull()
            val year = rawYear?.let { if (it < 100) it + 2000 else it }
            if (day != null && month != null && year != null) runCatching {
                java.time.LocalDate.of(year, month, day).toString()
            }.getOrNull() else null
        }.orEmpty()
        val validity = lines.firstNotNullOfOrNull { line ->
            Regex("(?i)\\bvigencia\\s*(?:de)?\\s*(\\d{1,4})\\s*d[ií]as?\\b").find(line.text)?.groupValues?.get(1)?.toIntOrNull()
        }?.takeIf { it in 1..3650 }
        return MedicationPrescriptionScan(
            titleDiagnosis = labeled(Regex("(?i)\\bdiagn[oó]stico\\s*[:\\-–]\\s*(.{2,160})")),
            doctorName = labeled(Regex("(?i)\\b(?:m[eé]dico|doctor(?:a)?|dr\\.?|dra\\.?)\\s*[:\\-–]\\s*(.{2,120})")),
            issueDate = date,
            validityDays = validity,
        )
    }

    private fun pickActiveIngredient(lines: List<OcrLine>): String = lines.firstNotNullOfOrNull { line ->
        Regex("(?i)(?:principio\\s+activo|composici[oó]n)\\s*[:\\-–]\\s*([^;\\n]{2,120})")
            .find(line.text)?.groupValues?.get(1)?.trim()?.takeIf(String::isNotBlank)
    }.orEmpty()

    private fun pickStock(lines: List<OcrLine>): Int? = lines.firstNotNullOfOrNull { line ->
        Regex("(?i)\\b(?:existencias?\\s+actuales?|stock\\s+actual)\\s*[:\\-–]?\\s*(\\d{1,5})\\b")
            .find(line.text)?.groupValues?.get(1)?.toIntOrNull()?.takeIf { it >= 0 }
    }

    private fun pickMinimumStock(lines: List<OcrLine>): Int? = lines.firstNotNullOfOrNull { line ->
        Regex("(?i)\\b(?:existencia\\s+m[ií]nima|stock\\s+m[ií]nimo)\\s*[:\\-–]?\\s*(\\d{1,5})\\b")
            .find(line.text)?.groupValues?.get(1)?.toIntOrNull()?.takeIf { it >= 0 }
    }

    private fun pickPharmaceuticalForm(text: String): String {
        val normalized = normalize(text)
        val forms = listOf(
            "tableta" to "Tableta", "comprimido" to "Comprimido", "capsula" to "Cápsula",
            "jarabe" to "Jarabe", "suspension" to "Suspensión", "gotas" to "Gotas",
            "inyeccion" to "Inyección", "inyectable" to "Inyectable", "inhalador" to "Inhalador",
            "pomada" to "Pomada", "unguento" to "Ungüento", "crema" to "Crema", "gel" to "Gel",
            "parche" to "Parche", "supositorio" to "Supositorio", "solucion" to "Solución",
        )
        return forms.firstOrNull { Regex("\\b${it.first}\\w*\\b").containsMatchIn(normalized) }?.second.orEmpty()
    }

    private fun pickAdministrationRoute(text: String): String {
        val normalized = normalize(text)
        return when {
            Regex("\\b(?:via\\s+)?oral\\b").containsMatchIn(normalized) -> "Oral"
            Regex("\\bsublingual\\b").containsMatchIn(normalized) -> "Sublingual"
            Regex("\\b(?:via\\s+)?topica\\b").containsMatchIn(normalized) -> "Tópica"
            Regex("\\boftalmica\\b|\\ben\\s+los\\s+ojos\\b").containsMatchIn(normalized) -> "Oftálmica"
            Regex("\\bintramuscular\\b").containsMatchIn(normalized) -> "Intramuscular"
            Regex("\\bintravenosa\\b").containsMatchIn(normalized) -> "Intravenosa"
            Regex("\\brectal\\b").containsMatchIn(normalized) -> "Rectal"
            else -> ""
        }
    }

    private fun pickIngestionInstructions(text: String): String {
        val normalized = normalize(text)
        val options = listOf(
            "en ayunas" to "En ayunas", "con alimentos" to "Con alimentos", "despues de comer" to "Después de comer",
            "antes de comer" to "Antes de comer", "evitar lacteos" to "Evitar lácteos", "evitar alcohol" to "Evitar alcohol",
        )
        return options.firstOrNull { it.first in normalized }?.second.orEmpty()
    }

    private fun prescriptionName(source: OcrLine, enumerated: Boolean, hasContinuation: Boolean): String? {
        if (source.confidence < 0.58f) return null
        val line = source.text
        val normalized = normalize(line)
        if (notesStart.containsMatchIn(normalized) || documentField.containsMatchIn(normalized) ||
            instructionStart.containsMatchIn(normalized) || explicitPresentation.matches(line)) return null
        val explicit = explicitName.matchEntire(line)?.groupValues?.get(1)
        val content = explicit ?: line
        val concentration = strength.find(content)
        if (concentration == null && containerWords.containsMatchIn(normalize(content))) return null
        val prefix = (concentration?.let { content.substring(0, it.range.first) } ?: content)
            .trim().trimEnd('–', '—', ':', '-', '·', '(').trimEnd()
        val candidate = nameCandidate(prefix).takeIf { source.confidence >= 0.78f }
        val catalogMatch = catalogName(prefix, allowFuzzy = source.confidence >= 0.86f && concentration != null)
        if (explicit != null && source.confidence >= 0.64f) return catalogMatch ?: candidate
        if (concentration != null || enumerated || hasContinuation) return catalogMatch ?: candidate
        return catalogMatch?.takeIf { tokenize(it).size == tokenize(prefix).size }
    }

    private fun clean(lines: List<OcrLine>): List<OcrLine> = lines.mapNotNull { line ->
            val text = line.text
                .replace(whitespace, " ")
                .trim()
                .trim('|', '·', '-', ';')
                .replace(enumeration, "")
                .trim()
            if (text.length < 2) null else OcrLine(text, line.heightPx, line.topPx, line.confidence)
    }

    private fun parseEntry(cleaned: List<OcrLine>, detectedName: String? = null): MedicationLabelGuess {
        if (cleaned.isEmpty()) return MedicationLabelGuess()
        val joined = cleaned.joinToString("\n") { it.text }
        val name = detectedName ?: pickName(cleaned)
        return MedicationLabelGuess(
            name = name,
            presentation = pickPresentation(cleaned),
            dose = pickDose(cleaned, name),
            activeIngredient = pickActiveIngredient(cleaned),
            concentration = pickDose(cleaned, name),
            pharmaceuticalForm = pickPharmaceuticalForm(joined),
            administrationRoute = pickAdministrationRoute(joined),
            amountPerDose = (prescribedAmount.find(joined) ?: amountWithDirections.find(joined))?.groupValues?.get(1).orEmpty(),
            ingestionInstructions = pickIngestionInstructions(joined),
            currentStock = pickStock(cleaned),
            minimumStockAlert = pickMinimumStock(cleaned),
            frequency = pickFrequency(joined),
            anchorTime = pickAnchorTime(joined),
        )
    }

    /**
     * Ajusta un resultado externo (por ejemplo de un modelo en la nube) a los formatos que usa
     * el formulario: nombres sin mayúsculas gritadas, dosis normalizadas y frecuencia válida.
     */
    fun refine(guess: MedicationLabelGuess): MedicationLabelGuess = guess.copy(
        name = if (guess.name.isBlank()) "" else catalogName(guess.name) ?: tidyName(guess.name),
        presentation = tidyPresentation(guess.presentation),
        dose = tidyDose(guess.dose),
        activeIngredient = tidyName(guess.activeIngredient),
        concentration = tidyDose(guess.concentration),
        pharmaceuticalForm = guess.pharmaceuticalForm.trim().take(80),
        administrationRoute = guess.administrationRoute.trim().take(80),
        amountPerDose = guess.amountPerDose.trim().take(80),
        ingestionInstructions = guess.ingestionInstructions.trim().take(500),
        frequency = normalizeFrequency(guess.frequency),
        anchorTime = pickAnchorTime(guess.anchorTime),
    )

    private fun tidyDose(raw: String): String {
        val value = raw.replace(whitespace, " ").trim()
        if (value.isEmpty()) return ""
        val match = strength.find(value)
        return if (match != null) formatStrength(match) else value.take(60)
    }

    private fun normalizeFrequency(raw: String): String {
        val value = raw.trim()
        if (value.isEmpty()) return ""
        MedicationSchedulePolicy.frequencyOptions.firstOrNull { it.equals(value, ignoreCase = true) }
            ?.let { return it }
        return pickFrequency(value)
    }

    private fun pickName(lines: List<OcrLine>): String {
        lines.forEach { line ->
            explicitName.find(line.text)?.groupValues?.get(1)?.let { explicit ->
                val value = tidyName(removeTrailingFormWord(brandPrefix(explicit) ?: explicit))
                if (line.confidence >= 0.55f && value.length in 3..64) return value
            }
        }
        // El catálogo reconoce el medicamento aunque el OCR cambie una letra o venga la sal.
        val ranked = lines.withIndex().sortedWith(
            compareByDescending<IndexedValue<OcrLine>> { it.value.heightPx }
                .thenBy { it.value.topPx }
                .thenBy { it.index },
        )
        ranked.forEach { (_, line) ->
            if (line.confidence >= 0.45f) {
                val exact = catalogName(line.text, allowFuzzy = false)
                val fuzzySupported = line.confidence >= 0.86f &&
                    (strength.containsMatchIn(line.text) || lines.any { strength.containsMatchIn(it.text) })
                (exact ?: catalogName(line.text, allowFuzzy = fuzzySupported))?.let { return it }
            }
        }
        // Sin catálogo, la marca suele ser el texto más grande del empaque.
        ranked.forEach { (_, line) -> if (line.confidence >= 0.72f) nameCandidate(line.text)?.let { return it } }
        return ""
    }

    private fun nameCandidate(raw: String): String? {
        val text = raw.trim().trim('®', '™', '.', ',', ':', '-', '|')
        if (text.length < 3 || text.length > 64) return null
        val prefix = brandPrefix(text) ?: return null
        val withoutForm = removeTrailingFormWord(prefix)
        if (withoutForm.length < 3 || withoutForm.any(Char::isDigit)) return null
        val tokens = tokenize(withoutForm)
        if (tokens.isEmpty() || tokens.size > 5) return null
        if (tokens.any { it in stopWords || it in formWords }) return null
        if (tokens.any { it.length > 24 }) return null
        if (tokens.all { it.length < 3 }) return null
        return tidyName(withoutForm)
    }

    private fun catalogName(raw: String, allowFuzzy: Boolean = true): String? {
        val rawTokens = raw.split(Regex("[^\\p{L}\\p{N}]+")).filter(String::isNotBlank)
        if (rawTokens.isEmpty()) return null
        val tokens = rawTokens.map { foldOcr(normalize(it)) }
        var hit: CatalogEntry? = null
        var bestScore = 0
        catalog.forEach { entry ->
            val size = entry.folded.size
            if (size == 0 || size > tokens.size) return@forEach
            for (start in 0..tokens.size - size) {
                val slice = tokens.subList(start, start + size)
                val exact = slice == entry.folded
                val fuzzy = allowFuzzy && !exact && slice.indices.all { i -> closeEnough(slice[i], entry.folded[i]) }
                if (!exact && !fuzzy) continue
                val score = size * 100 + entry.display.length * 2 + if (exact) 60 else 0
                if (score > bestScore) {
                    bestScore = score
                    hit = entry
                }
            }
        }
        return hit?.display
    }

    /** Toma el texto desde el inicio hasta la primera unidad, número suelto o separador. */
    private fun brandPrefix(text: String): String? {
        val tokens = text.split(' ', '/', ',', ';', ':', '(', ')', '|').filter(String::isNotBlank)
        val kept = mutableListOf<String>()
        for (token in tokens) {
            val normalized = normalize(token)
            val numeric = token.all { it.isDigit() || it == '.' || it == ',' || it == '-' }
            if (numeric || normalized in setOf("mg", "ml", "mcg", "ug", "g", "ui", "%")) break
            if (token.none { it.isLetter() }) break
            kept.add(token)
            if (kept.size == 6) break
        }
        val result = kept.joinToString(" ").trim().trim('®', '™')
        return result.takeIf { it.any(Char::isLetter) }
    }

    private fun removeTrailingFormWord(value: String): String {
        var result = value.trim()
        while (true) {
            val tokens = tokenize(result)
            val last = tokens.lastOrNull() ?: return result
            if (last !in formWords) return result
            result = result.split(whitespace).dropLast(1).joinToString(" ").trim()
            if (result.isBlank()) return ""
        }
    }

    private fun pickPresentation(lines: List<OcrLine>): String {
        lines.forEach { line ->
            explicitPresentation.find(line.text)?.groupValues?.get(1)?.let { return tidyPresentation(it) }
        }
        val patterns = listOf(containerPresentation, unitCountPresentation)
        for (pattern in patterns) {
            lines.forEach { line ->
                if (presentationNoise.containsMatchIn(line.text)) return@forEach
                pattern.find(line.text)?.value?.let { match ->
                    val value = tidyPresentation(match)
                    if (value.length >= 4) return value
                }
            }
        }
        return ""
    }

    private fun pickDose(lines: List<OcrLine>, name: String): String {
        val nameTokens = tokenize(name)
        val candidates = lines.mapIndexedNotNull { index, line ->
            val match = strength.find(line.text) ?: return@mapIndexedNotNull null
            val unit = normalizeUnit(match.groupValues[2])
            val hasRatio = match.groupValues[3].isNotBlank() ||
                match.groupValues[4].isNotBlank() ||
                line.text.contains('/')
            // "Frasco con 120 ml" o "Tubo con 30 g" son la presentación, no la dosis.
            if (!hasRatio && unit in setOf("ml", "g") && containerWords.containsMatchIn(line.text)) {
                return@mapIndexedNotNull null
            }
            val lineTokens = tokenize(line.text)
            val nearName = nameTokens.isNotEmpty() && nameTokens.any { token -> lineTokens.any { it == token } }
            DoseCandidate(formatStrength(match), index, line.heightPx, nearName)
        }
        return candidates.sortedWith(
            compareByDescending<DoseCandidate> { it.nearName }
                .thenByDescending { it.height }
                .thenBy { it.index },
        ).firstOrNull()?.value.orEmpty()
    }

    private fun formatStrength(match: MatchResult): String {
        val base = "${match.groupValues[1]} ${normalizeUnit(match.groupValues[2])}"
        val perNumber = match.groupValues[3]
        val perUnit = match.groupValues[4]
        if (perUnit.isBlank()) return base
        val per = if (perNumber.isBlank()) normalizeUnit(perUnit) else "$perNumber ${normalizeUnit(perUnit)}"
        return "$base / $per"
    }

    private fun normalizeUnit(unit: String): String = when (val clean = unit.replace(".", "").lowercase(Locale.ROOT)) {
        "ui" -> "UI"
        "µg", "ug" -> "mcg"
        else -> clean
    }

    private fun pickFrequency(text: String): String {
        intervalHours.find(text)?.groupValues?.get(1)?.let { raw ->
            val hours = raw.toIntOrNull() ?: numberWords[raw.lowercase(Locale.ROOT)] ?: return@let
            MedicationSchedulePolicy.intervalFrequency(hours)?.let { return it }
        }
        listOf(compactInterval, qInterval).forEach { pattern ->
            pattern.find(text)?.groupValues?.get(1)?.toIntOrNull()?.let { hours ->
                MedicationSchedulePolicy.intervalFrequency(hours)?.let { return it }
            }
        }
        val dayWord = intervalDays.find(text)?.groupValues?.get(1)?.lowercase(Locale.ROOT)
        when (dayWord) {
            "dos", "2" -> return "Cada 2 días"
            "tres", "3" -> return "Cada 3 días"
        }
        if (weeklyText.containsMatchIn(text)) return "Semanal"
        if (dailyText.containsMatchIn(text)) return "Diaria"
        return ""
    }

    private fun pickAnchorTime(text: String): String {
        amPmTime.find(text)?.let { match ->
            val hour = match.groupValues[1].toIntOrNull() ?: return@let
            val minute = match.groupValues[2].toIntOrNull() ?: 0
            val isPm = match.groupValues[3].lowercase(Locale.ROOT).startsWith("p")
            val converted = when {
                isPm && hour < 12 -> hour + 12
                !isPm && hour == 12 -> 0
                else -> hour
            }
            if (converted in 0..23 && minute in 0..59) return formatTime(converted, minute)
        }
        atTime.find(text)?.let { match ->
            val hour = match.groupValues[1].toIntOrNull() ?: return@let
            val minute = match.groupValues[2].toIntOrNull() ?: 0
            val period = match.groupValues[3].ifBlank { null }
            val converted = periodHour(hour, period) ?: return@let
            if (minute in 0..59) return formatTime(converted, minute)
        }
        val clock = clockTime.find(text)?.value
        if (clock != null) {
            val parts = clock.split(':')
            return "%02d:%02d".format(Locale.ROOT, parts[0].toInt(), parts[1].toInt())
        }
        return ""
    }

    private fun periodHour(hour: Int, period: String?): Int? {
        if (hour !in 0..23) return null
        val normalized = normalize(period.orEmpty())
        return when {
            normalized.startsWith("tarde") && hour < 12 -> hour + 12
            normalized.startsWith("noche") && hour == 12 -> 0
            normalized.startsWith("noche") && hour < 12 -> hour + 12
            else -> hour
        }
    }

    private fun formatTime(hour: Int, minute: Int): String =
        "%02d:%02d".format(Locale.ROOT, hour, minute)

    private fun tidyPresentation(value: String): String {
        val trimmed = value
            .replace(whitespace, " ")
            .replace(trailingStrength, "$1")
            .trim()
            .trim('.', ',', ';', ':', '-')
        return titleIfMostlyUpperCase(trimmed)
    }

    private val trailingStrength = Regex(
        "(?i)^(.*\\b(?:tabletas?|grageas?|c[aá]psulas?|comprimidos?|sobres?|sachets?|parches?|supositorios?|ampolletas?|[aá]mpulas?|viales?)\\b.*?)\\s+(?:de|con)\\s+\\d.*$",
    )

    private fun tidyName(value: String): String {
        val cleaned = value.replace(whitespace, " ").trim().trim('.', ',', ';', ':', '-', '®', '™')
        return titleIfMostlyUpperCase(cleaned)
    }

    /** El empaque suele venir en mayúsculas; se pasa a mayúscula inicial para poder leerlo. */
    private fun titleIfMostlyUpperCase(value: String): String {
        val letters = value.filter(Char::isLetter)
        if (letters.length < 3) return value
        val upper = letters.count(Char::isUpperCase)
        if (upper * 10 < letters.length * 6) return value
        return value.lowercase(Locale.ROOT).replaceFirstChar { it.titlecase(Locale.ROOT) }
    }

    /** Corrige confusiones típicas del OCR antes de comparar contra el catálogo. */
    private fun foldOcr(token: String): String = token
        .replace("rn", "m")
        .replace('0', 'o')
        .replace('1', 'l')
        .replace('5', 's')
        .replace('8', 'b')

    private fun closeEnough(observed: String, expected: String): Boolean {
        if (observed == expected) return true
        val size = min(observed.length, expected.length)
        if (size < 6 || observed.first() != expected.first()) return false
        return levenshteinWithin(observed, expected, if (size >= 10) 2 else 1)
    }

    private fun levenshteinWithin(a: String, b: String, limit: Int): Boolean {
        if (abs(a.length - b.length) > limit) return false
        var previous = IntArray(b.length + 1) { it }
        var current = IntArray(b.length + 1)
        for (i in 1..a.length) {
            current[0] = i
            var rowMin = current[0]
            for (j in 1..b.length) {
                val cost = if (a[i - 1] == b[j - 1]) 0 else 1
                current[j] = minOf(current[j - 1] + 1, previous[j] + 1, previous[j - 1] + cost)
                if (current[j] < rowMin) rowMin = current[j]
            }
            if (rowMin > limit) return false
            val swap = previous
            previous = current
            current = swap
        }
        return previous[b.length] <= limit
    }

    private fun tokenize(value: String): List<String> =
        normalize(value).split(Regex("[^a-z0-9]+")).filter(String::isNotBlank)

    private fun normalize(value: String): String = Normalizer
        .normalize(value.lowercase(Locale.ROOT), Normalizer.Form.NFD)
        .replace(Regex("\\p{M}+"), "")
}

/** Ejecuta el reconocimiento de texto en el teléfono: la imagen no se sube ni se conserva. */
internal object MedicationLabelReader {
    private const val TIMEOUT_MS = 15_000L
    private val executor = Executors.newFixedThreadPool(2)
    private val main by lazy { Handler(Looper.getMainLooper()) }

    fun read(
        context: Context,
        uri: Uri,
        document: MedicationDocument,
        onResult: (MedicationScanResult?, String?) -> Unit,
    ): () -> Unit {
        val appContext = context.applicationContext
        val pending = AtomicReference<((MedicationScanResult?, String?) -> Unit)?>(onResult)
        val timeout = Runnable {
            pending.getAndSet(null)?.invoke(null, "La lectura tardó demasiado. Prueba con una foto más cercana o escribe los datos a mano.")
        }
        fun complete(result: MedicationScanResult?, error: String? = null) {
            main.post {
                main.removeCallbacks(timeout)
                pending.getAndSet(null)?.invoke(result, error)
            }
        }
        main.postDelayed(timeout, TIMEOUT_MS)
        val worker = executor.submit {
            val bitmap: Bitmap
            val rotation: Int
            try {
                val maxEdge = if (document == MedicationDocument.PRESCRIPTION) 2800 else 1920
                val decoded = decodeImage(appContext, uri, maxEdge)
                bitmap = improveExposure(decoded.first)
                if (bitmap !== decoded.first) decoded.first.recycle()
                rotation = decoded.second
            } catch (failure: Exception) {
                Log.w("MedicationScan", "No se pudo abrir la imagen (${failure.javaClass.simpleName})")
                complete(null, "No se pudo abrir la imagen. Intenta con otra foto o con una imagen de la galería.")
                return@submit
            }
            if (pending.get() == null) {
                bitmap.recycle()
                return@submit
            }
            val readError = "No se pudo leer la imagen. Revisa el enfoque y la iluminación e intenta otra vez."
            val recognizer = runCatching { TextRecognition.getClient(TextRecognizerOptions.DEFAULT_OPTIONS) }
                .getOrElse { bitmap.recycle(); complete(null, readError); return@submit }
            val recognition = runCatching { recognizer.process(InputImage.fromBitmap(bitmap, rotation)) }
                .getOrElse { bitmap.recycle(); recognizer.close(); complete(null, readError); return@submit }
            recognition.addOnCompleteListener(executor) { task ->
                try {
                    if (pending.get() != null) {
                        val result = runCatching {
                            if (task.isSuccessful) MedicationLabelParser.readDocument(task.result.toOcrLines(), document) else null
                        }.getOrNull()
                        complete(result, readError.takeIf { result == null })
                    }
                } finally {
                    recognizer.close()
                    bitmap.recycle()
                }
            }
        }
        return {
            pending.set(null)
            main.removeCallbacks(timeout)
            worker.cancel(true)
        }
    }

    private fun decodeImage(context: Context, uri: Uri, maxEdge: Int): Pair<Bitmap, Int> {
        val resolver = context.contentResolver
        if (Build.VERSION.SDK_INT >= 28) {
            val source = if (uri.scheme == "file") ImageDecoder.createSource(File(requireNotNull(uri.path)))
                else ImageDecoder.createSource(resolver, uri)
            val bitmap = ImageDecoder.decodeBitmap(source) { decoder, info, _ ->
                decoder.allocator = ImageDecoder.ALLOCATOR_SOFTWARE
                val edge = maxOf(info.size.width, info.size.height)
                if (edge > maxEdge) {
                    decoder.setTargetSize(
                        (info.size.width.toLong() * maxEdge / edge).toInt().coerceAtLeast(1),
                        (info.size.height.toLong() * maxEdge / edge).toInt().coerceAtLeast(1),
                    )
                }
            }
            return bitmap to 0 // ImageDecoder applies the image orientation.
        }
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        resolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, bounds) }
        check(bounds.outWidth > 0 && bounds.outHeight > 0)
        var sample = 1
        while (maxOf(bounds.outWidth, bounds.outHeight) / sample > maxEdge) sample *= 2
        val rotation = runCatching {
                resolver.openInputStream(uri)?.use {
                    when (ExifInterface(it).getAttributeInt(ExifInterface.TAG_ORIENTATION, ExifInterface.ORIENTATION_NORMAL)) {
                        ExifInterface.ORIENTATION_ROTATE_90 -> 90
                        ExifInterface.ORIENTATION_ROTATE_180 -> 180
                        ExifInterface.ORIENTATION_ROTATE_270 -> 270
                        else -> 0
                    }
                }
        }.getOrNull() ?: 0
        val bitmap = resolver.openInputStream(uri)?.use {
            BitmapFactory.decodeStream(it, null, BitmapFactory.Options().apply { inSampleSize = sample })
        }
        return checkNotNull(bitmap) to rotation
    }

    /** Only correct low-exposure or low-contrast images; ordinary photos stay byte-for-byte intact. */
    private fun improveExposure(source: Bitmap): Bitmap {
        val histogram = IntArray(256)
        val step = (maxOf(source.width, source.height) / 240).coerceAtLeast(1)
        var samples = 0
        for (y in 0 until source.height step step) for (x in 0 until source.width step step) {
            val pixel = source.getPixel(x, y)
            val gray = ((android.graphics.Color.red(pixel) * 299 + android.graphics.Color.green(pixel) * 587 +
                android.graphics.Color.blue(pixel) * 114) / 1000).coerceIn(0, 255)
            histogram[gray]++
            samples++
        }
        fun percentile(fraction: Float): Int {
            val target = (samples * fraction).toInt().coerceAtLeast(1)
            var cumulative = 0
            histogram.forEachIndexed { value, count ->
                cumulative += count
                if (cumulative >= target) return value
            }
            return 255
        }
        val low = percentile(0.05f)
        val middle = percentile(0.50f)
        val high = percentile(0.95f)
        val range = high - low
        if (range >= 78 && middle in 105..238) return source

        val scale = (172f / range.coerceAtLeast(72)).coerceIn(1f, 1.52f)
        val target = if (middle < 105) 150f else 128f
        val offset = target - scale * middle
        val matrix = ColorMatrix(floatArrayOf(
            scale, 0f, 0f, 0f, offset,
            0f, scale, 0f, 0f, offset,
            0f, 0f, scale, 0f, offset,
            0f, 0f, 0f, 1f, 0f,
        ))
        val paint = Paint(Paint.FILTER_BITMAP_FLAG).apply { colorFilter = ColorMatrixColorFilter(matrix) }
        return Bitmap.createBitmap(source.width, source.height, Bitmap.Config.ARGB_8888).also { enhanced ->
            Canvas(enhanced).drawBitmap(source, 0f, 0f, paint)
        }
    }

    private fun Text.toOcrLines(): List<OcrLine> = textBlocks.flatMap { block -> block.lines }.map { line ->
        val box = line.boundingBox
        OcrLine(line.text, box?.height() ?: 0, box?.top ?: 0, line.confidence.coerceIn(0f, 1f))
    }.sortedBy { it.topPx }
}
